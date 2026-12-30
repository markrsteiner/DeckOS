// DeckOS's background tasks and timers on the PC: each gets its turn whenever the screen's code waits, always in the same
// order. Only one runs at a time, so this shows what screens look like, not whether two tasks can trip over each other.
// Windows fibers, named here because windows.h uses names the Cardputer's libraries need.
extern "C" { __declspec(dllimport) void* __stdcall ConvertThreadToFiber(void*); __declspec(dllimport) void* __stdcall CreateFiber(size_t, void (__stdcall*)(void*), void*);
  __declspec(dllimport) void __stdcall SwitchToFiber(void*); __declspec(dllimport) void __stdcall DeleteFiber(void*);
  struct PcHeapSummary { unsigned long size; size_t allocated, committed, reserved, most; }; __declspec(dllimport) int __stdcall HeapSummary(void*, unsigned long, PcHeapSummary*); __declspec(dllimport) void* __stdcall GetProcessHeap(); }
size_t pcMemoryInUse() { PcHeapSummary all = { sizeof(all) }; return HeapSummary(GetProcessHeap(), 0, &all) ? all.allocated : 0; }   // everything new and malloc have given out
#include <Arduino.h>
struct PcTask { void* fiber; void (*run)(void*); void* argument; uint64_t wakeUs; bool done; };
static std::vector<PcTask*> tasks; static PcTask* current = nullptr; static void* mainFiber = nullptr;
struct PcTimer { esp_timer_create_args_t what; uint64_t everyUs = 0, nextUs = 0; }; static std::vector<PcTimer*> timers;
static void __stdcall taskMain(void* p) { PcTask* t = (PcTask*)p; try { t->run(t->argument); } catch (pc::Stop&) {} t->done = true; SwitchToFiber(mainFiber); }
BaseType_t xTaskCreatePinnedToCore(void (*run)(void*), const char*, uint32_t, void* argument, unsigned, TaskHandle_t* handle, int) {
  if (!mainFiber) mainFiber = ConvertThreadToFiber(nullptr);
  PcTask* t = new PcTask{ nullptr, run, argument, pc::nowUs, false }; t->fiber = CreateFiber(256 * 1024, taskMain, t); tasks.push_back(t); if (handle) *handle = t; return pdPASS;
}
void vTaskDelete(TaskHandle_t h) { PcTask* t = h ? (PcTask*)h : current; if (!t) return; t->done = true; if (t == current) SwitchToFiber(mainFiber); }
TaskHandle_t xTaskGetCurrentTaskHandle() { return current ? (void*)current : (void*)&tasks; }
esp_err_t esp_timer_create(const esp_timer_create_args_t* a, esp_timer_handle_t* out) { *out = new PcTimer{ *a }; timers.push_back(*out); return ESP_OK; }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { t->everyUs = us; t->nextUs = pc::nowUs + us; return ESP_OK; }
esp_err_t esp_timer_restart(esp_timer_handle_t t, uint64_t us) { return t->everyUs ? esp_timer_start_periodic(t, us) : ESP_ERR_INVALID_STATE; }
esp_err_t esp_timer_stop(esp_timer_handle_t t) { t->everyUs = 0; return ESP_OK; }
esp_err_t esp_timer_delete(esp_timer_handle_t t) { timers.erase(std::remove(timers.begin(), timers.end(), t), timers.end()); delete t; return ESP_OK; }
void pc::waitUntil(uint64_t us) {
  if (current) { current->wakeUs = us; SwitchToFiber(mainFiber); return; }   // a background task: back to the screen's code until it's time
  while (pc::nowUs < us) {
    uint64_t next = std::min(us, pc::nowUs + 1000);
    pc::nowUs = next;
    for (size_t i = 0; i < timers.size(); ++i) if (timers[i]->everyUs && timers[i]->nextUs <= pc::nowUs) { timers[i]->nextUs += timers[i]->everyUs; timers[i]->what.callback(timers[i]->what.arg); }
    for (size_t i = 0; i < tasks.size(); ++i) if (!tasks[i]->done && tasks[i]->wakeUs <= pc::nowUs) { current = tasks[i]; tasks[i]->wakeUs = pc::nowUs + 1000; SwitchToFiber(tasks[i]->fiber); current = nullptr; }
    for (size_t i = 0; i < tasks.size(); ++i) if (tasks[i]->done) {
#ifndef __SANITIZE_ADDRESS__   // the memory checker's marks on an ended task's stack would be held against the next task that gets it
      DeleteFiber(tasks[i]->fiber);
#endif
      delete tasks[i]; tasks.erase(tasks.begin() + i--); }
  }
}
