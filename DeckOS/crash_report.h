// =====================================================================
//  Crash report: after a crash-restart, read the core dump the chip saved
//  to flash and show where it died (program counter + backtrace). Also
//  appends it to /deckos/crash-log.txt on the SD card.
// =====================================================================
#pragma once
#include "core.h"
#include <esp_core_dump.h>

std::vector<String> crashDumpLines;    // filled at boot when a dump exists

const char* exceptionCauseText(uint32_t cause) {
  switch (cause) {
    case 0:  return "illegal instruction";
    case 2:  return "instruction fetch error";
    case 3:  return "load/store error";
    case 6:  return "divide by zero";
    case 9:  return "unaligned access";
    case 28: return "bad read (null pointer?)";
    case 29: return "bad write (null pointer?)";
    default: return "other";
  }
}

void readCrashDump() {
  crashDumpLines.clear();
  if (esp_core_dump_image_check() != ESP_OK) return;
  esp_core_dump_summary_t* summary = (esp_core_dump_summary_t*)malloc(sizeof(esp_core_dump_summary_t));
  if (!summary) return;
  if (esp_core_dump_get_summary(summary) == ESP_OK) {
    char line[64];
    snprintf(line, sizeof(line), "TASK %s  CAUSE %lu (%s)", summary->exc_task, (unsigned long)summary->ex_info.exc_cause, exceptionCauseText(summary->ex_info.exc_cause));
    crashDumpLines.push_back(line);
    snprintf(line, sizeof(line), "PC %08lX  ADDR %08lX", (unsigned long)summary->exc_pc, (unsigned long)summary->ex_info.exc_vaddr);
    crashDumpLines.push_back(line);
    String backtrace = "BT";
    uint32_t depth = summary->exc_bt_info.depth > 16 ? 16 : summary->exc_bt_info.depth;
    for (uint32_t index = 0; index < depth; ++index) {
      snprintf(line, sizeof(line), " %08lX", (unsigned long)summary->exc_bt_info.bt[index]);
      backtrace += line;
    }
    if (summary->exc_bt_info.corrupted) backtrace += " (cut)";
    crashDumpLines.push_back(backtrace);
  }
  free(summary);
  esp_core_dump_image_erase();     // so the same dump isn't shown twice
}

void saveCrashDumpToSd(const String& headline) {
  if (crashDumpLines.empty() || !sdCardMounted) return;
  File logFile = SD.open("/deckos/crash-log.txt", FILE_APPEND);
  if (!logFile) { logf(LEVEL_ERROR, "BOOT", "can't write /deckos/crash-log.txt"); return; }
  logFile.println("---- " + headline);
  for (auto& line : crashDumpLines) logFile.println(line);
  logFile.close();
}
