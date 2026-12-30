// =====================================================================
//  "WHAT IS THIS?": the Cardputer introduces itself and shows how to use it. It talks, in its own way, and there's water to
//  tip, a song to play, a drum kit, singing and some math on the way.
//
//  tutorial_lesson.h decides what happens, tutorial_screen.h draws it, tutorial_voice.h makes the sounds. This file connects
//  them to the keys, the speaker, the tilt sensor and the microphone.
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include "chime.h"
#include "tutorial_screen.h"
#include <math.h>
#include <memory>
#include <new>

static bool tutorialFnAloneHeld() {
  if (!M5Cardputer.Keyboard.isPressed()) return false;
  Keyboard_Class::KeysState state = M5Cardputer.Keyboard.keysState();
  return state.fn && state.word.empty() && !state.enter && !state.del && !state.tab && !state.ctrl && !state.opt && !state.alt;
}

// Two shortcuts that work on every other screen would only confuse someone on their first one: holding OPT records a voice
// note, and the backslash key opens settings. Both are off while the tutorial runs and come back however it ends.
struct TutorialShortcutGuard {
  bool (*savedVoiceNote)() = voiceNoteHotkeyHook;
  bool (*savedAppSettings)() = appSettingsKeyHook;
  TutorialShortcutGuard() { voiceNoteHotkeyHook = nullptr; appSettingsKeyHook = nullptr; }
  ~TutorialShortcutGuard() { voiceNoteHotkeyHook = savedVoiceNote; appSettingsKeyHook = savedAppSettings; }
};

// The top-left ` key held by itself (a tap does nothing here, so it can't be hit by accident).
static bool tutorialLeaveKeyHeld() {
  if (displayTimedOut || !M5Cardputer.Keyboard.isPressed()) return false;
  Keyboard_Class::KeysState state = M5Cardputer.Keyboard.keysState();
  return state.word.size() == 1 && state.word[0] == '`';
}

static const TutorialColors tutorialColors() {
  return { theme.background, theme.dark, theme.dim, theme.normal, theme.bright, theme.accent, theme.info, theme.good, theme.alert, SLOT_BLACK, SLOT_PAPER };
}
static void tutorialText(const char* words, int x, int top, int size, bool centered, uint16_t color) {
  screenCanvas.setFont(size == 0 ? FONT_SMALL : size == 1 ? FONT_BODY : &fonts::DejaVu18);
  screenCanvas.setTextDatum(centered ? top_center : top_left);
  screenCanvas.setTextColor(color);
  screenCanvas.drawString(words, x, top);
}

static int tutorialWidth(const char* words) { screenCanvas.setFont(FONT_BODY); return (int)screenCanvas.textWidth(words); }

// One look at the keyboard, in the course's words. The top-left key (ESC) means the same as DEL here, as everywhere.
static KeySample readTutorialKey(bool& escape) {
  KeySample sample;
  sample.screenWasOff = displayTimedOut;
  KeyPress press = readNavigationKey();
  escape = press.any && press.escape;
  sample.keysDown = M5Cardputer.Keyboard.isPressed();
  sample.isRepeat = press.autoRepeat;
  if (!press.any || press.escape) return sample;
  char typed = press.typedCharacter;
  if (typed >= 'A' && typed <= 'Z') typed += 32;
  int volumeStep = volumeStepFromKey(press);
  sample.key = press.enter ? LessonInput::Ok : press.back ? LessonInput::Back : press.right ? LessonInput::Right : press.left ? LessonInput::Left :
               press.up ? LessonInput::Up : press.down ? LessonInput::Down : volumeStep > 0 ? LessonInput::Louder : volumeStep < 0 ? LessonInput::Softer :
               typed >= 'a' && typed <= 'z' ? LessonInput::Letter : typed >= '0' && typed <= '9' ? LessonInput::Digit : LessonInput::Other;
  sample.letter = typed;
  return sample;
}

// A yes / no question with its keys in plain sight. OK is yes; ESC or DEL is no.
static bool askInTutorial(const TutorialQuestion& ask) {
  FreshPressGate gate;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    bool escape;
    LessonInput key = gate.accept(readTutorialKey(escape));
    if (key == LessonInput::Ok) return true;
    if (key == LessonInput::Back || escape) return false;
    drawTutorialQuestion(screenCanvas, tutorialText, ask, millis(), tutorialColors());
    presentFrame();
    waitForNextFrame();
  }
}

// Progress has its own little store, so nothing here can touch any other setting.
static TutorialPlace loadTutorialPlace() {
  Preferences store;
  if (!store.begin("dg_tutor", true)) return {};   // never opened before
  uint32_t saved = store.getUInt("place", 0);
  store.end();
  return unpackTutorialPlace(saved);
}
static void saveTutorialPlace(const TutorialPlace& place) {
  Preferences store;
  bool written = store.begin("dg_tutor", false) && store.putUInt("place", packTutorialPlace(place)) == sizeof(uint32_t);
  store.end();
  if (!written) logf(LEVEL_WARN, "TUTORIAL", "couldn't save progress");   // the lesson carries on regardless
}

// Everything the tutorial plays. One channel streams what goes on for a while (the voice, or the song's backing), a little at
// a time so the picture never waits; three more play single hits and notes. Silent if the volume is 0, the radio is on in
// the background or there's no memory for it: nothing else changes then.
class TutorialSound {
 public:
  ~TutorialSound() { stop(); takeBack(); release(); }
  // Once a frame. `line` is what it's saying and `lineMs` when it began; `song`, or their own singing, replaces the voice while it plays.
  void service(const SpeechLine* line, uint32_t lineMs, SongBacking* song, uint32_t songMs, const SongSnippet* singing = nullptr, uint32_t singingMs = 0) {
    if (speakerVolume == 0 || audioEngineRunning() || displayTimedOut) { stop(); return; }
    if (!start()) return;
    if (speakerVolume != volume) { volume = speakerVolume; M5Cardputer.Speaker.setVolume(volume); }
    const uint32_t beganMs = singing ? singingMs : song ? songMs : lineMs;
    const void* source = singing ? (const void*)singing : song ? (const void*)song : (const void*)line;
    const int rate = singing ? SongSnippet::RATE : VOICE_RATE;
    if (source != playing || beganMs != playingSinceMs) {   // something new to say: drop what's left of the old
      M5Cardputer.Speaker.stop(STREAM_CHANNEL);
      voice.reset(); playing = source; playingSinceMs = beganMs; positionMs = -1;
    }
    if (!source) return;
    const float now = (float)(int32_t)(millis() - beganMs) + HEARD_LATER_MS;
    if (positionMs < 0 || !M5Cardputer.Speaker.isPlaying(STREAM_CHANNEL)) positionMs = now;   // just starting, or it ran dry: pick up where the picture is
    const float end = singing ? (float)singing->lengthMs() : song ? (float)SONG_LENGTH_MS : (float)line->durationMs() + 200;
    for (int tries = 0; tries < 2 && positionMs < end && M5Cardputer.Speaker.isPlaying(STREAM_CHANNEL) < 2; ++tries) {
      int16_t* block = stream + nextBlock * BLOCK_SAMPLES;
      if (singing) singing->render((int)(positionMs * rate / 1000), block, BLOCK_SAMPLES); else if (song) song->render(positionMs, block, BLOCK_SAMPLES); else voice.render(*line, positionMs, block, BLOCK_SAMPLES);
      if (!M5Cardputer.Speaker.playRaw(block, BLOCK_SAMPLES, rate, false, 1, STREAM_CHANNEL, false)) break;
      nextBlock = (nextBlock + 1) % BLOCKS;
      positionMs += BLOCK_SAMPLES * 1000.0f / rate;
    }
  }
  void drum(DrumSound which) { if (int8_t* room = hitRoom()) playHit(renderDrum(which, room, HIT_SAMPLES)); }
  void pluck(float hz) { if (int8_t* room = hitRoom()) playHit(renderPluck(hz, 0.45f, room, HIT_SAMPLES)); }
  void blip(float fromHz, float toHz, float seconds) { if (int8_t* room = hitRoom()) playHit(renderBlip(fromHz, toHz, seconds, room, HIT_SAMPLES)); }
  void play(LessonSound sound, int note) {
    switch (sound) {
      case LessonSound::Good:   pluck(440); pluck(659.3f); break;
      case LessonSound::Step:   blip(660, 700, 0.04f); break;
      case LessonSound::Miss:   blip(200, 150, 0.12f); break;
      case LessonSound::Snare:  drum(DrumSound::Snare); break;
      case LessonSound::Tom:    drum(DrumSound::Tom); break;
      case LessonSound::Cymbal: drum(DrumSound::Cymbal); break;
      case LessonSound::Note:   pluck(songNoteHz(note)); break;
      case LessonSound::Dud:    blip(130, 90, 0.07f); break;
      case LessonSound::Ring:   blip(500, 1300, 0.22f); break;
      case LessonSound::Right:  blip(700, 1050, 0.12f); break;
      case LessonSound::Wrong:  blip(170, 85, 0.3f); break;
      case LessonSound::None:   break;
    }
  }
  // The memory of the single hits holds the singing for a moment, so it costs nothing extra. No hits until it's wiped and back.
  int8_t* lend() {
    stop();
    if (!makeRoom()) return nullptr;
    memset(hits, 0, HITS * HIT_SAMPLES);
    lent = true;
    return hits;
  }
  void takeBack() {
    if (!lent) return;
    if (on) M5Cardputer.Speaker.stop(STREAM_CHANNEL);
    memset(hits, 0, HITS * HIT_SAMPLES); memset(stream, 0, BLOCKS * BLOCK_SAMPLES * sizeof(int16_t));
    lent = false;
  }
  // Before the microphone (they share their wires), another screen, or a real app.
  void stop() {
    if (on) M5Cardputer.Speaker.end();
    on = false; playing = nullptr; playingSinceMs = 0;
  }

 private:
  static constexpr int BLOCKS = 4, BLOCK_SAMPLES = 800, HITS = 4, HIT_SAMPLES = 10000, STREAM_CHANNEL = 0;   // 50 ms blocks
  static_assert(HITS * HIT_SAMPLES >= SongSnippet::SAMPLES, "the singing has to fit");
  static constexpr float HEARD_LATER_MS = 35;   // from handing over a block to hearing it
  bool makeRoom() {
    if (!stream) stream = (int16_t*)heap_caps_malloc(BLOCKS * BLOCK_SAMPLES * sizeof(int16_t), MALLOC_CAP_8BIT);
    if (!hits) hits = (int8_t*)heap_caps_malloc(HITS * HIT_SAMPLES, MALLOC_CAP_8BIT);
    if (!stream || !hits) { release(); return false; }
    return true;
  }
  bool start() {
    if (on) return true;
    if (M5Cardputer.Mic.isRunning() || M5Cardputer.Speaker.isRunning() || !makeRoom()) return false;
    on = M5Cardputer.Speaker.begin();
    volume = speakerVolume;
    if (on) M5Cardputer.Speaker.setVolume(volume);
    return on;
  }
  void release() { heap_caps_free(stream); heap_caps_free(hits); stream = nullptr; hits = nullptr; }
  int8_t* hitRoom() {
    if (!on || lent) return nullptr;
    nextHit = (nextHit + 1) % HITS;
    M5Cardputer.Speaker.stop(1 + nextHit);   // the oldest one
    return hits + nextHit * HIT_SAMPLES;
  }
  void playHit(int count) { M5Cardputer.Speaker.playRaw(hits + nextHit * HIT_SAMPLES, count, VOICE_RATE, false, 1, 1 + nextHit, true); }

  bool on = false, lent = false;
  uint8_t volume = 0;
  int16_t* stream = nullptr;
  int8_t* hits = nullptr;
  int nextBlock = 0, nextHit = 0;
  WahVoice voice;
  const void* playing = nullptr;
  uint32_t playingSinceMs = 0;
  float positionMs = -1;
};

// The microphone, on only during the singing. Each block of sound becomes one loudness number and is wiped straight away.
// Five seconds go to the snippet, which stays in memory until it was played back once: nothing is ever saved, logged or
// sent. The destructor turns it off on every way out.
class TutorialMicrophone {
 public:
  ~TutorialMicrophone() { stop(); }
  bool isOn() const { return blocks != nullptr; }
  bool start() {
    if (isOn()) return true;
    blocks = (int16_t*)heap_caps_calloc(BLOCKS * BLOCK_SAMPLES, sizeof(int16_t), MALLOC_CAP_8BIT);
    if (!blocks) return false;
    queued = finished = 0;
    switchToMicrophone();
    if (!M5Cardputer.Mic.isRunning()) { stop(); return false; }
    return true;
  }
  void stop() {
    if (!isOn()) return;
    uint32_t waitStartMs = millis();
    while (M5Cardputer.Mic.isRecording() && millis() - waitStartMs < 300) delay(5);
    releaseMicrophone();   // before the memory goes
    memset(blocks, 0, BLOCKS * BLOCK_SAMPLES * sizeof(int16_t));
    heap_caps_free(blocks);
    blocks = nullptr;
  }
  // The loudest finished block since last time, or -1 if none is ready. Never waits. `keep`: gets a copy.
  int read(SongSnippet* keep) {
    if (!isOn()) return -1;
    const bool stereo = micSetupIsStereo(micSetupMode);
    int level = -1;
    for (uint32_t ready = queued - M5Cardputer.Mic.isRecording(); finished < ready; ++finished) {
      int16_t* block = blocks + finished % BLOCKS * BLOCK_SAMPLES;
      level = max(level, soundLevel(block, BLOCK_SAMPLES, stereo ? 2 : 1));
      if (keep) keep->feed(block, BLOCK_SAMPLES, stereo ? 2 : 1);
      memset(block, 0, BLOCK_SAMPLES * sizeof(int16_t));
    }
    while (queued - finished < 2 && M5Cardputer.Mic.isRecording() < 2) {
      if (!M5Cardputer.Mic.record(blocks + queued % BLOCKS * BLOCK_SAMPLES, BLOCK_SAMPLES, RECORD_SAMPLE_RATE, stereo)) break;
      ++queued;
    }
    return level;
  }
 private:
  static constexpr uint32_t BLOCKS = 3, BLOCK_SAMPLES = 1024;
  int16_t* blocks = nullptr;
  uint32_t queued = 0, finished = 0;
};

// Holding ESC (the top-left key) for a second leaves, from anywhere in here. A tap is just a key.
class LeaveHold {
 public:
  static constexpr uint32_t HOLD_MS = 1000;
  // `escape`: Fn and ESC together, which leaves at once.
  bool update(uint32_t nowMs, bool escape) {
    if (!tutorialLeaveKeyHeld()) sinceMs = 0;
    else if (!sinceMs) sinceMs = nowMs ? nowMs : 1;
    return escape || (sinceMs && nowMs - sinceMs >= HOLD_MS);
  }
  void reset() { sinceMs = 0; }
  void draw(uint32_t nowMs) const { if (sinceMs && nowMs - sinceMs > 250) drawProgressBar(70, 126, 100, 6, min(1.0f, (float)(nowMs - sinceMs) / HOLD_MS), theme.accent); }
 private:
  uint32_t sinceMs = 0;
};

static void readTutorialTilt(GlassTilt& tilt, uint32_t nowMs, bool learning) {
  float x = 0, y = 0, z = 0;
  if (M5.Imu.isEnabled() && M5.Imu.update() && M5.Imu.getAccel(&x, &y, &z)) tilt.feed(x, y, z, nowMs, learning);
}

// Who it is and what it can do, before it asks for anything.
static void showIntroduction() {
  TutorialSound sound;
  SpeechLine* speech = new (std::nothrow) SpeechLine();
  if (!speech) return;
  FreshPressGate gate;
  LeaveHold leave;
  const uint8_t savedVolume = speakerVolume;
  for (int index = 0; index <= INTRO_LINE_COUNT; ++index) {
    const char* words = index < INTRO_LINE_COUNT ? INTRO_LINES[index] : INTRO_LAST_LINE;
    speech->set(words, INTRO_SLOWNESS);
    const uint32_t startedMs = millis();
    bool beeped = index != INTRO_BEEP_LINE, skipAll = false, filledIn = false;   // filledIn: the first OK showed all the words, the next moves on
    for (;;) {
      M5Cardputer.update();
      serviceNetwork();
      bool escape;
      const LessonInput key = gate.accept(readTutorialKey(escape));
      const uint32_t now = millis(), age = now - startedMs;
      if (index && !displayTimedOut) resetDisplayIdle();   // it's talking
      if (index && leave.update(now, escape)) { skipAll = true; break; }
      if (key == LessonInput::Ok) {
        if (index == 0 || filledIn || age >= speech->durationMs()) break;
        filledIn = true;
      }
      if (index && age > speech->durationMs() + INTRO_READ_MS) break;
      if (!beeped && (filledIn || age > speech->durationMs())) { sound.blip(880, 900, 0.1f); beeped = true; }
      drawIntroduction(screenCanvas, tutorialText, tutorialWidth, *speech, index, words, filledIn ? 60000u : age, now, tutorialColors());
      if (index) leave.draw(now);
      drawHintBar("OK next  ESC (hold) skip  -/= volume");
      presentFrame();
      if (key == LessonInput::Louder || key == LessonInput::Softer) speakerVolume = movedVolume(speakerVolume, key == LessonInput::Louder);
      sound.service(filledIn ? nullptr : speech, startedMs, nullptr, 0);
      waitForNextFrame();
    }
    if (skipAll) break;
  }
  delete speech;
  if (speakerVolume != savedVolume) saveSettings();
}

// The course. False if they left early.
static bool runTutorialCourse() {
  static constexpr uint32_t HELP_HOLD_MS = 400;   // Fn: the same 0.4 s as the real help card
  GiftMessage gift;
  gift.set(GIFT_TO, GIFT_FROM, GIFT_MESSAGE);
  TutorialPlace place = loadTutorialPlace();
  if (place.isPartWay()) { if (!askInTutorial(ASK_CARRY_ON)) place.stepIndex = 0; }
  else showIntroduction();

  std::unique_ptr<TutorialLesson> lesson(new (std::nothrow) TutorialLesson());
  std::unique_ptr<LiquidGlass> glass(new (std::nothrow) LiquidGlass());
  std::unique_ptr<SongBacking> backing(new (std::nothrow) SongBacking());
  if (!lesson) { logf(LEVEL_WARN, "TUTORIAL", "not enough memory"); return false; }
  lesson->glass = glass.get();
  lesson->volumePercent = speakerVolume * 100 / 255;
  lesson->start(millis(), place.stepIndex, esp_random(), !gift.isEmpty());
  TutorialCourse& course = lesson->course;
  uint8_t savedVolume = speakerVolume;
  FreshPressGate gate;
  LeaveHold leave;
  TutorialSound sound;
  TutorialMicrophone microphone;
  bool microphoneTried = false, helpUp = false;
  uint32_t helpSinceMs = 0;
  uint32_t lettersHeld = 0;   // one bit for each letter that is down, for the music games
  int giftPage = 0;
  while (!course.finished) {
    M5Cardputer.update();
    serviceNetwork();
    bool escape;
    const KeySample sample = readTutorialKey(escape);
    LessonInput key = gate.accept(sample);
    uint32_t now = millis();

    if (leave.update(now, escape)) {
      microphone.stop();   // never on behind another screen
      microphoneTried = false;
      sound.stop();
      if (askInTutorial(ASK_LEAVE)) break;
      gate.requireRelease();
      leave.reset();
      lesson->resumed(millis());
      continue;
    }

    // Fn by itself never arrives as a key, so it is timed here
    if (!tutorialFnAloneHeld() || displayTimedOut) helpSinceMs = 0;
    else if (!helpSinceMs) helpSinceMs = now ? now : 1;
    const bool helpNow = helpSinceMs && now - helpSinceMs >= HELP_HOLD_MS;
    if (key == LessonInput::None && helpNow != helpUp) key = helpNow ? LessonInput::HelpShown : LessonInput::HelpHidden;
    helpUp = helpNow;

    if (key == LessonInput::Louder || key == LessonInput::Softer) {   // always work, but only the volume step counts them
      speakerVolume = movedVolume(speakerVolume, key == LessonInput::Louder);
      lesson->volumePercent = speakerVolume * 100 / 255;
      if (course.rewarding || course.step().kind != StepKind::Adjust) key = LessonInput::None;
    }

    // The music games look at every letter that is down, because the next one often lands before the last is let go
    if (lesson->wantsLetters() && !displayTimedOut) {
      uint32_t held = 0;
      if (M5Cardputer.Keyboard.isPressed())
        for (char typed : M5Cardputer.Keyboard.keysState().word) { typed |= 32; if (typed >= 'a' && typed <= 'z') held |= 1u << (typed - 'a'); }
      else if (key == LessonInput::Letter) lesson->letterDown(sample.letter, now);   // the PC's test keys are never "down"
      for (char letter = 'a'; letter <= 'z'; ++letter) if ((held & ~lettersHeld) >> (letter - 'a') & 1) lesson->letterDown(letter, now);
      lettersHeld = held;
      if (key != LessonInput::Ok) key = LessonInput::None;   // OK fills in the words
    }
    readTutorialTilt(lesson->tilt, now, course.step().id < 30 || (course.step().id == 31 && now - course.sinceMs < 1500));   // reading and pressing keys: held the normal way
    // Nobody presses a key while it talks, or while they tip the water. Three minutes at most, for a Cardputer left on a table.
    if (!displayTimedOut && now - course.sinceMs < 180000 && (course.rewarding || course.step().kind == StepKind::Talk || course.playing(LessonGame::Liquid) || course.playing(LessonGame::Rhythm) || course.playing(LessonGame::Replay))) resetDisplayIdle();

    // The microphone: they said yes one step ago. Off as soon as the singing is over or the screen sleeps.
    LessonExtras extras;
    CourseEvent event = CourseEvent::None;
    if (!lesson->wantsMicrophone() || displayTimedOut) { microphone.stop(); microphoneTried = false; }
    else {
      if (!microphoneTried) { microphoneTried = true; lesson->snippet.borrow(sound.lend()); microphone.start(); lesson->microphoneStarted(millis()); }
      const uint32_t heardAt = millis();   // not `now`: turning the microphone on takes a while
      const int level = microphone.read(lesson->keepsSinging(heardAt) ? &lesson->snippet : nullptr);
      if (level >= 0) event = lesson->heard(level, heardAt);
      if (lesson->ear.singingNow(heardAt)) resetDisplayIdle();
      if (!lesson->ear.works(heardAt)) microphone.stop();
      extras.listening = microphone.isOn(); extras.microphoneWorks = microphone.isOn();
      now = millis();
    }

    // The message, if this build has one: OK turns the page until the last one, DEL turns back
    const bool readingCard = course.step().id == MESSAGE_STEP && !course.rewarding;
    if (!readingCard) giftPage = 0;
    else if (key == LessonInput::Ok && giftPage + 1 < giftPageCount(gift, tutorialWidth)) { ++giftPage; key = LessonInput::None; }
    else if (key == LessonInput::Back) { if (giftPage) --giftPage; key = LessonInput::None; }

    if (event == CourseEvent::None) event = lesson->press(key, sample.letter, now);
    if (event == CourseEvent::None && !displayTimedOut) event = lesson->update(now);
    if (updateTutorialPlace(place, course, event)) {
      saveTutorialPlace(place);
      if (speakerVolume != savedVolume) { saveSettings(); savedVolume = speakerVolume; }   // their choice survives a flat battery
    }
    if (event == CourseEvent::CourseDone) break;
    if (!lesson->wantsMicrophone()) microphone.stop();   // before he says anything
    if (!lesson->needsSnippet() || (displayTimedOut && lesson->wantsMicrophone())) { lesson->snippet.borrow(nullptr); sound.takeBack(); }   // wiped

    const uint32_t frameMs = millis();
    if (readingCard && !course.rewarding) drawGiftCard(screenCanvas, tutorialText, tutorialWidth, gift, giftPage, tutorialColors());
    else drawLessonScreen(screenCanvas, tutorialText, tutorialWidth, *lesson, frameMs, tutorialColors(), extras);
    leave.draw(frameMs);
    drawHintBar(course.step().id > 80 ? ",/ turn  OK open  ESC home  TAB all" : "OK yes  ESC back  ,/ move  -/= volume");   // what the help card shows while Fn is held
    presentFrame();
    if (!microphone.isOn()) {
      const bool singing = course.playing(LessonGame::Rhythm) && !lesson->rhythm.warmingUp() && backing;
      sound.service(lesson->talksAloud() ? &lesson->speech : nullptr, lesson->lineStartedMs(), singing ? backing.get() : nullptr, lesson->rhythm.startMs(),
                    course.playing(LessonGame::Replay) ? &lesson->snippet : nullptr, lesson->replayStartMs());
      int note;
      for (LessonSound next = lesson->takeSound(note); next != LessonSound::None; next = lesson->takeSound(note)) sound.play(next, note);
    }
    waitForNextFrame();
  }
  if (speakerVolume != savedVolume) saveSettings();
  return course.finished;
}

// The boring stuff, easy to skip: what the machine is made of and how it was built.
static void runTutorialNerdStuff() {
  TutorialSound sound;
  FreshPressGate gate;
  int card = 0;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    bool escape;
    LessonInput key = gate.accept(readTutorialKey(escape));
    int before = card;
    if (escape || !moveNerdCard(card, key)) return;
    drawNerdCard(screenCanvas, tutorialText, card, millis(), tutorialColors());
    drawHintBar("OK next  , back  ESC skip");
    presentFrame();
    if (card != before) sound.blip(440.0f + card * 40.0f, 480.0f + card * 40.0f, 0.05f);
    sound.service(nullptr, 0, nullptr, 0);
    waitForNextFrame();
  }
}

// DeckOS.ino sets this: what is asked when the lessons are over (Wi-Fi, where they are), however the tutorial was opened.
void (*lessonsOverHook)() = nullptr;

void runTutorialApp() {
  bool finished;
  {
    TutorialShortcutGuard shortcutsOff;
    finished = runTutorialCourse();
    if (finished) runTutorialNerdStuff();
  }
  if (finished && lessonsOverHook) lessonsOverHook();
}

// ---------------------------------------------------------------- starting by itself (rules: TutorialAutoStart)
static TutorialAutoStart loadTutorialAutoStart() {
  TutorialAutoStart start;
  Preferences store;
  if (store.begin("dg_tutor", true)) { start.left = store.getUChar("auto", 0); store.end(); }
  return start;
}
static bool saveTutorialAutoStart(const TutorialAutoStart& start) {
  Preferences store;
  bool written = store.begin("dg_tutor", false) && store.putUChar("auto", start.left) == 1;
  store.end();
  return written;
}
