// =====================================================================
//  PAGER: iPhone notifications over Bluetooth, using Apple's built-in
//  notification sharing for accessories (ANCS). No app on the phone.
//
//  Bluetooth needs about 36 KB of memory that the radio also wants, so the
//  Cardputer restarts into pager mode, and restarts again when you leave.
//  In pager mode Wi-Fi stays off, the CPU runs slower, and the screen
//  sleeps until a notification comes in.
// =====================================================================
#pragma once
#include "esp_coexist.h"
#include "pager_rules.h"
#include "core.h"
#include "deckos_network.h"
#include "deckos_dates.h"
#include "background_alerts.h"
#include "ancs_discovery.h"   // per-characteristic descriptor ranges (host-tested)
#include "app_keyboard.h"     // keyboard mode: its own boot flag (btInUse below), entered from the PAGER prompt
#include <esp_attr.h>
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
extern "C" void ble_store_config_init(void);

// ---------------------------------------------------------------- restart into pager mode
RTC_NOINIT_ATTR uint32_t pagerBootMagic;
static const uint32_t PAGER_BOOT_MAGIC = 0x61F7E200;
bool bootedIntoPagerMode() { return pagerBootMagic == PAGER_BOOT_MAGIC; }

// The Arduino core frees Bluetooth's memory at startup unless this says it's
// needed. It's only "needed" on a pager-mode boot, so the radio keeps that
// memory the rest of the time.
extern "C" bool btInUse(void) { return pagerBootMagic == PAGER_BOOT_MAGIC || keyboardBootMagic == KEYBOARD_BOOT_MAGIC; }

void restartIntoPagerMode() { pagerBootMagic = PAGER_BOOT_MAGIC; delay(50); esp_restart(); }
void restartOutOfPagerMode() { pagerBootMagic = 0; delay(50); esp_restart(); }

// ---------------------------------------------------------------- settings
// The pager and Settings share dingVol in Preferences.

void loadPagerSettings() {
  settingsStore.begin("dg_core", true);
  pagerDingVolume = settingsStore.getUChar("dingVol", 170);
  settingsStore.end();
}
void savePagerSettings() {
  settingsStore.begin("dg_core", false);
  settingsStore.putUChar("dingVol", pagerDingVolume);
  settingsStore.end();
}

// ---------------------------------------------------------------- notifications we keep
enum AncsCategory : uint8_t { ANCS_OTHER = 0, ANCS_INCOMING_CALL, ANCS_MISSED_CALL, ANCS_VOICEMAIL, ANCS_SOCIAL, ANCS_SCHEDULE,
                              ANCS_EMAIL, ANCS_NEWS, ANCS_HEALTH, ANCS_BUSINESS, ANCS_LOCATION, ANCS_ENTERTAINMENT };
const char* ancsCategoryNames[12] = { "OTHER", "CALL", "MISSED CALL", "VOICEMAIL", "MESSAGE", "CALENDAR", "EMAIL", "NEWS", "HEALTH", "WORK", "LOCATION", "MEDIA" };

static const uint8_t ANCS_FLAG_SILENT = 1, ANCS_FLAG_IMPORTANT = 2, ANCS_FLAG_PRE_EXISTING = 4, ANCS_FLAG_POSITIVE_ACTION = 8, ANCS_FLAG_NEGATIVE_ACTION = 16;

struct PagerNotification {
  uint32_t notificationUid;
  uint8_t category, flags;
  bool detailsLoaded, forHistory;   // forHistory: new, and not in the history file yet
  char appIdentifier[48];
  char title[66];
  char message[162];
  char phoneDate[20];          // "20261127T160412" from the phone
  uint32_t receivedAtMs;
};

static const int PAGER_MAX_KEPT = 16;
PagerNotification* pagerNotifications = nullptr;   // newest first; only allocated in pager mode, so other apps keep the memory
volatile int pagerNotificationCount = 0;
portMUX_TYPE pagerLock = portMUX_INITIALIZER_UNLOCKED;

// Set by the Bluetooth task, read by the screen loop.
volatile bool pagerWakeForNewAlert = false;     // a fresh (not old, not silent) notification arrived
volatile uint32_t pagerNewestAlertUid = 0;
volatile bool pagerListChanged = false;

int findNotificationSlot(uint32_t notificationUid) {
  for (int index = 0; index < pagerNotificationCount; ++index) if (pagerNotifications[index].notificationUid == notificationUid) return index;
  return -1;
}

// ---------------------------------------------------------------- Bluetooth state
enum PagerLinkState { LINK_STARTING, LINK_WAITING, LINK_SECURING, LINK_READY, LINK_NO_ANCS };
volatile PagerLinkState pagerLinkState = LINK_STARTING;
volatile uint16_t pagerConnection = BLE_HS_CONN_HANDLE_NONE;
uint8_t pagerOwnAddressType = 0;
char pagerLinkDetail[48] = "";

// Apple Notification Center Service and its three characteristics
static const ble_uuid128_t ANCS_SERVICE_UUID   = BLE_UUID128_INIT(0xd0, 0x00, 0x2d, 0x12, 0x1e, 0x4b, 0x0f, 0xa4, 0x99, 0x4e, 0xce, 0xb5, 0x31, 0xf4, 0x05, 0x79);
static const ble_uuid128_t ANCS_NOTIFY_UUID    = BLE_UUID128_INIT(0xbd, 0x1d, 0xa2, 0x99, 0xe6, 0x25, 0x58, 0x8c, 0xd9, 0x42, 0x01, 0x63, 0x0d, 0x12, 0xbf, 0x9f);
static const ble_uuid128_t ANCS_CONTROL_UUID   = BLE_UUID128_INIT(0xd9, 0xd9, 0xaa, 0xfd, 0xbd, 0x9b, 0x21, 0x98, 0xa8, 0x49, 0xe1, 0x45, 0xf3, 0xd8, 0xd1, 0x69);
static const ble_uuid128_t ANCS_DATA_UUID      = BLE_UUID128_INIT(0xfb, 0x7b, 0x7c, 0xce, 0x6a, 0xb3, 0x44, 0xbe, 0xb5, 0x4b, 0xd6, 0x24, 0xe9, 0xc6, 0xea, 0x22);
static const ble_uuid16_t PHONE_TIME_SERVICE_UUID = BLE_UUID16_INIT(0x1805);
static const ble_uuid16_t PHONE_CURRENT_TIME_UUID = BLE_UUID16_INIT(0x2A2B);
uint16_t phoneTimeServiceStart = 0, phoneTimeServiceEnd = 0;
uint8_t phoneTimePacket[10];   // Bluetooth CTS Current Time: Exact Time 256 and Adjust Reason
bool phoneTimePending = false;

uint16_t ancsServiceStart = 0, ancsServiceEnd = 0;
uint16_t ancsNotifyValueHandle = 0, ancsControlValueHandle = 0, ancsDataValueHandle = 0;
uint16_t ancsNotifyConfigHandle = 0, ancsDataConfigHandle = 0;
// Every characteristic in the ANCS service, including ones DeckOS doesn't use,
// so each descriptor search can stop right before the next characteristic.
static const int ANCS_MAX_CHARACTERISTICS = 8;
AncsCharacteristicRecord ancsCharacteristics[ANCS_MAX_CHARACTERISTICS];
int ancsCharacteristicCount = 0;

// Details are asked for one notification at a time.
static const int PAGER_QUEUE_SIZE = 24;
uint32_t* detailQueue = nullptr;          // PAGER_QUEUE_SIZE entries, allocated in pager mode only
int detailQueueCount = 0;
bool detailRequestInFlight = false;
uint32_t detailRequestUid = 0;
uint32_t detailRequestSentMs = 0;
static const int DATA_SOURCE_BUFFER_BYTES = 512;
uint8_t* dataSourceBuffer = nullptr;      // allocated in pager mode only
// One incoming notification packet. Used only inside BLE_GAP_EVENT_NOTIFY_RX on the NimBLE host task (5 KB
// stack), so it lives on the heap instead of that stack.
static const int NOTIFY_PACKET_BYTES = 256;
uint8_t* notifyPacketBuffer = nullptr;
int dataSourceLength = 0;

int pagerGapEvent(struct ble_gap_event* event, void* argument);

// ---------------------------------------------------------------- plain-English status lines (max 47 characters)
// NimBLE reports a disconnect as BLE_HS_HCI_ERR(HCI reason).
void describeDisconnect(int reason, char* text, size_t capacity) {
  if (reason == BLE_HS_HCI_ERR(BLE_ERR_REM_USER_CONN_TERM))   snprintf(text, capacity, "Phone ended the connection");
  else if (reason == BLE_HS_HCI_ERR(BLE_ERR_CONN_SPVN_TMO))   snprintf(text, capacity, "Phone out of range (signal lost)");
  else if (reason == BLE_HS_HCI_ERR(BLE_ERR_CONN_TERM_LOCAL)) snprintf(text, capacity, "DeckOS ended the connection");
  else if (reason == BLE_HS_HCI_ERR(BLE_ERR_CONN_TERM_MIC))   snprintf(text, capacity, "Pairing keys don't match. Re-pair");
  else if (reason == BLE_HS_HCI_ERR(BLE_ERR_REM_USER_CONN_TERM + 1) || reason == BLE_HS_HCI_ERR(BLE_ERR_REM_USER_CONN_TERM + 2))
    snprintf(text, capacity, "Phone ended it (busy or powering off)");
  else snprintf(text, capacity, "Phone disconnected (code %d)", reason);
}

// Turning alerts on is refused with an ATT error when the phone wants pairing again.
void describeSubscribeFailure(bool forAlertText, int status, char* text, size_t capacity) {
  if (status == BLE_HS_ATT_ERR(BLE_ATT_ERR_INSUFFICIENT_AUTHEN) || status == BLE_HS_ATT_ERR(BLE_ATT_ERR_INSUFFICIENT_ENC))
    snprintf(text, capacity, "Phone wants a new pairing. Forget DeckOS");
  else if (status == BLE_HS_ETIMEOUT) snprintf(text, capacity, "Phone didn't answer. Moving closer helps");
  else snprintf(text, capacity, "Phone refused %s (code %d)", forAlertText ? "alert text" : "alerts", status);
}

void startPagerAdvertising() {
  // Raw advertising packet: flags + "I'd like Apple's notification service"
  // (a service solicitation), which is what makes iOS offer notification sharing.
  uint8_t advertisement[3 + 18];
  int length = 0;
  advertisement[length++] = 2; advertisement[length++] = 0x01; advertisement[length++] = 0x06;
  advertisement[length++] = 17; advertisement[length++] = 0x15;
  memcpy(advertisement + length, ANCS_SERVICE_UUID.value, 16); length += 16;
  int advertisingStatus = ble_gap_adv_set_data(advertisement, length);
  if (advertisingStatus) logf(LEVEL_ERROR, "PAGER", "advertising data rejected (%d)", advertisingStatus);
  const char* deviceName = "DeckOS";
  uint8_t scanResponse[2 + 16];
  scanResponse[0] = 1 + strlen(deviceName); scanResponse[1] = 0x09;
  memcpy(scanResponse + 2, deviceName, strlen(deviceName));
  advertisingStatus = ble_gap_adv_rsp_set_data(scanResponse, 2 + strlen(deviceName));
  if (advertisingStatus) logf(LEVEL_ERROR, "PAGER", "scan response rejected (%d)", advertisingStatus);

  struct ble_gap_adv_params parameters;
  memset(&parameters, 0, sizeof(parameters));
  parameters.conn_mode = BLE_GAP_CONN_MODE_UND;
  parameters.disc_mode = BLE_GAP_DISC_MODE_GEN;
  parameters.itvl_min = 320;   // 200 ms (in 0.625 ms steps): slower = less power, still finds the phone fast
  parameters.itvl_max = 480;   // 300 ms
  advertisingStatus = ble_gap_adv_start(pagerOwnAddressType, nullptr, BLE_HS_FOREVER, &parameters, pagerGapEvent, nullptr);
  if (advertisingStatus && advertisingStatus != BLE_HS_EALREADY) {
    logf(LEVEL_ERROR, "PAGER", "advertising didn't start (%d)", advertisingStatus);
    snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Bluetooth can't be found (code %d)", advertisingStatus);
  } else {
    logf(LEVEL_INFO, "PAGER", "advertising, waiting for the phone");
  }
  pagerLinkState = LINK_WAITING;
}

// Called from the BLE host task and (after a timeout) the screen task, so the
// queue and the in-flight flag only change under pagerLock.
void sendNextDetailRequest() {
  if (pagerLinkState != LINK_READY || !ancsControlValueHandle) return;
  portENTER_CRITICAL(&pagerLock);
  if (detailRequestInFlight || detailQueueCount == 0) { portEXIT_CRITICAL(&pagerLock); return; }
  uint32_t notificationUid = detailQueue[0];
  memmove(detailQueue, detailQueue + 1, (detailQueueCount - 1) * sizeof(uint32_t));
  detailQueueCount--;
  detailRequestInFlight = true;
  portEXIT_CRITICAL(&pagerLock);
  // Get Notification Attributes: app id, title (64 max), message (160 max), date
  uint8_t command[] = { 0x00,
                        (uint8_t)(notificationUid), (uint8_t)(notificationUid >> 8), (uint8_t)(notificationUid >> 16), (uint8_t)(notificationUid >> 24),
                        0x00,                 // app identifier
                        0x01, 64, 0x00,       // title
                        0x03, 160, 0x00,      // message
                        0x05 };               // date
  detailRequestUid = notificationUid;
  detailRequestSentMs = millis();
  dataSourceLength = 0;
  int writeStatus = ble_gattc_write_flat(pagerConnection, ancsControlValueHandle, command, sizeof(command), nullptr, nullptr);
  if (writeStatus != 0) {
    detailRequestInFlight = false;
    logf(LEVEL_ERROR, "PAGER", "asking for notification %lu details failed (%d)", (unsigned long)notificationUid, writeStatus);
  } else {
    logf(LEVEL_DEBUG, "PAGER", "asked for notification %lu details", (unsigned long)notificationUid);
  }
}

void queueDetailRequest(uint32_t notificationUid) {
  bool alreadyQueued = false, queueFull = false;
  portENTER_CRITICAL(&pagerLock);
  for (int index = 0; index < detailQueueCount; ++index) if (detailQueue[index] == notificationUid) alreadyQueued = true;
  if (!alreadyQueued) { if (detailQueueCount >= PAGER_QUEUE_SIZE) queueFull = true; else detailQueue[detailQueueCount++] = notificationUid; }
  portEXIT_CRITICAL(&pagerLock);
  if (alreadyQueued) return;
  if (queueFull) { logf(LEVEL_WARN, "PAGER", "detail queue full, skipped notification %lu", (unsigned long)notificationUid); return; }
  sendNextDetailRequest();
}

// Tell the phone to do the notification's action (answer/decline a call, clear a message).
void performNotificationAction(uint32_t notificationUid, bool positiveAction) {
  if (pagerLinkState != LINK_READY || !ancsControlValueHandle) return;
  uint8_t command[] = { 0x02, (uint8_t)(notificationUid), (uint8_t)(notificationUid >> 8), (uint8_t)(notificationUid >> 16), (uint8_t)(notificationUid >> 24), (uint8_t)(positiveAction ? 0 : 1) };
  int actionStatus = ble_gattc_write_flat(pagerConnection, ancsControlValueHandle, command, sizeof(command), nullptr, nullptr);
  if (actionStatus) logf(LEVEL_ERROR, "PAGER", "notification action failed (%d)", actionStatus);
  else logf(LEVEL_INFO, "PAGER", "sent %s action for notification %lu", positiveAction ? "positive" : "negative", (unsigned long)notificationUid);
}

// Notification Source: something was added, changed, or removed on the phone.
void handleNotificationSource(const uint8_t* data, int length) {
  if (length < 8) { logf(LEVEL_WARN, "PAGER", "short Notification Source packet (%d bytes)", length); return; }
  uint8_t eventId = data[0], eventFlags = data[1], categoryId = data[2];
  uint32_t notificationUid = data[4] | (data[5] << 8) | (data[6] << 16) | ((uint32_t)data[7] << 24);
  logf(LEVEL_DEBUG, "PAGER", "notification %lu: event %d, flags 0x%02X, category %d", (unsigned long)notificationUid, eventId, eventFlags, categoryId);
  const bool isNew = eventId == 0 && !(eventFlags & ANCS_FLAG_PRE_EXISTING) && !(eventFlags & ANCS_FLAG_SILENT);
  portENTER_CRITICAL(&pagerLock);
  int slot = findNotificationSlot(notificationUid);
  if (eventId == 2) {   // removed
    if (slot >= 0) {
      for (int index = slot; index < pagerNotificationCount - 1; ++index) pagerNotifications[index] = pagerNotifications[index + 1];
      pagerNotificationCount--;
    }
  } else {
    if (slot < 0) {
      // new one goes on top; the oldest falls off the end
      int keep = min((int)pagerNotificationCount, PAGER_MAX_KEPT - 1);
      for (int index = keep; index > 0; --index) pagerNotifications[index] = pagerNotifications[index - 1];
      pagerNotificationCount = keep + 1;
      slot = 0;
      memset(&pagerNotifications[0], 0, sizeof(PagerNotification));
      pagerNotifications[0].notificationUid = notificationUid;
      pagerNotifications[0].receivedAtMs = millis();
    }
    pagerNotifications[slot].category = categoryId;
    pagerNotifications[slot].flags = eventFlags;
    if (isNew) pagerNotifications[slot].forHistory = true;
  }
  pagerListChanged = true;
  portEXIT_CRITICAL(&pagerLock);
  if (eventId != 2) {
    queueDetailRequest(notificationUid);
    if (isNew) {
      pagerNewestAlertUid = notificationUid;
      // the ding waits until the details arrive (so the screen has something to show)
    }
  }
}

// Data Source: the details we asked for. Can arrive split across packets.
void handleDataSource(const uint8_t* data, int length) {
  if (!detailRequestInFlight) { logf(LEVEL_WARN, "PAGER", "Data Source packet (%d bytes) with no request waiting", length); return; }
  if (dataSourceLength + length > DATA_SOURCE_BUFFER_BYTES) {
    logf(LEVEL_WARN, "PAGER", "notification details too long, cut at %d bytes", DATA_SOURCE_BUFFER_BYTES);
    length = DATA_SOURCE_BUFFER_BYTES - dataSourceLength;
  }
  memcpy(dataSourceBuffer + dataSourceLength, data, length);
  dataSourceLength += length;
  // reply: 0x00, uid(4), then (attribute id, length lo, length hi, bytes...) x 4
  if (dataSourceLength < 5) return;
  int position = 5, attributesSeen = 0;
  char appIdentifier[48] = "", title[66] = "", message[162] = "", phoneDate[20] = "";
  while (position + 3 <= dataSourceLength) {
    uint8_t attributeId = dataSourceBuffer[position];
    int attributeLength = dataSourceBuffer[position + 1] | (dataSourceBuffer[position + 2] << 8);
    if (position + 3 + attributeLength > dataSourceLength) break;   // rest is still on its way
    const char* text = (const char*)dataSourceBuffer + position + 3;
    auto copyInto = [&](char* target, int capacity) { int count = min(attributeLength, capacity - 1); memcpy(target, text, count); target[count] = 0; };
    if (attributeId == 0) copyInto(appIdentifier, sizeof(appIdentifier));
    else if (attributeId == 1) copyInto(title, sizeof(title));
    else if (attributeId == 3) copyInto(message, sizeof(message));
    else if (attributeId == 5) copyInto(phoneDate, sizeof(phoneDate));
    position += 3 + attributeLength;
    attributesSeen++;
  }
  if (attributesSeen < 4) return;   // not complete yet

  uint32_t notificationUid = dataSourceBuffer[1] | (dataSourceBuffer[2] << 8) | (dataSourceBuffer[3] << 16) | ((uint32_t)dataSourceBuffer[4] << 24);
  portENTER_CRITICAL(&pagerLock);
  int slot = findNotificationSlot(notificationUid);
  if (slot >= 0) {
    PagerNotification& notification = pagerNotifications[slot];
    strncpy(notification.appIdentifier, appIdentifier, sizeof(notification.appIdentifier) - 1);
    strncpy(notification.title, title, sizeof(notification.title) - 1);
    strncpy(notification.message, message, sizeof(notification.message) - 1);
    strncpy(notification.phoneDate, phoneDate, sizeof(notification.phoneDate) - 1);
    notification.detailsLoaded = true;
    pagerListChanged = true;
  }
  portEXIT_CRITICAL(&pagerLock);
  if (notificationUid == pagerNewestAlertUid && slot >= 0) pagerWakeForNewAlert = true;
  dataSourceLength = 0;
  if (notificationUid != detailRequestUid) return;   // a late answer to an earlier question: the one we're waiting for still comes
  detailRequestInFlight = false;
  sendNextDetailRequest();
}

// ---------------------------------------------------------------- finding the service on the phone
bool ancsDiscoveryStarted = false;   // once per connection, even if encryption changes twice

// Discovery callbacks can still arrive after the phone dropped (with BLE_HS_ENOTCONN)
// or belong to an older connection. Those must not overwrite the current state.
bool discoveryCallbackIsCurrent(uint16_t connection, int status, const char* step) {
  if (connection == pagerConnection && status != BLE_HS_ENOTCONN) return true;
  logf(LEVEL_DEBUG, "PAGER", "ignoring %s result from an old connection (%d)", step, status);
  return false;
}

int onPhoneCurrentTime(uint16_t connection, const struct ble_gatt_error* error, struct ble_gatt_attr* attribute, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "phone clock read")) return 0;
  if (error->status || !attribute || !attribute->om) {
    logf(LEVEL_INFO, "CLOCK", "phone clock read unavailable (%d)", error->status);
    return 0;
  }
  uint8_t packet[sizeof(phoneTimePacket)];
  if (OS_MBUF_PKTLEN(attribute->om) != sizeof(packet) || os_mbuf_copydata(attribute->om, 0, sizeof(packet), packet) != 0) {
    logf(LEVEL_WARN, "CLOCK", "phone clock returned an invalid length");
    return 1;
  }
  portENTER_CRITICAL(&pagerLock);
  memcpy(phoneTimePacket, packet, sizeof(packet));
  phoneTimePending = true;
  portEXIT_CRITICAL(&pagerLock);
  return 1;  // only the first value is needed
}

int onPhoneTimeServiceFound(uint16_t connection, const struct ble_gatt_error* error, const struct ble_gatt_svc* service, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "phone clock service")) return 0;
  if (error->status == 0 && service) {
    phoneTimeServiceStart = service->start_handle;
    phoneTimeServiceEnd = service->end_handle;
  } else if (error->status == BLE_HS_EDONE && phoneTimeServiceStart) {
    int result = ble_gattc_read_by_uuid(connection, phoneTimeServiceStart, phoneTimeServiceEnd, &PHONE_CURRENT_TIME_UUID.u,
                                       onPhoneCurrentTime, nullptr);
    if (result) logf(LEVEL_INFO, "CLOCK", "couldn't start reading phone clock (%d)", result);
  } else {
    logf(LEVEL_INFO, "CLOCK", "phone's Current Time Service unavailable (%d)", error->status);
  }
  return 0;
}

void requestPhoneClock(uint16_t connection) {
  if (clockIsSet()) return;
  phoneTimeServiceStart = phoneTimeServiceEnd = 0;
  int result = ble_gattc_disc_svc_by_uuid(connection, &PHONE_TIME_SERVICE_UUID.u, onPhoneTimeServiceFound, nullptr);
  if (result) logf(LEVEL_INFO, "CLOCK", "couldn't look for phone clock (%d)", result);
}

int onConfigWritten(uint16_t connection, const struct ble_gatt_error* error, struct ble_gatt_attr* attribute, void* argument);

void subscribeTo(uint16_t configHandle) {
  static const uint8_t enableNotifications[2] = { 0x01, 0x00 };
  int writeStatus = ble_gattc_write_flat(pagerConnection, configHandle, enableNotifications, 2, onConfigWritten, (void*)(uintptr_t)configHandle);
  if (writeStatus != 0) {
    logf(LEVEL_ERROR, "PAGER", "couldn't send the subscribe for handle %u (%d)", configHandle, writeStatus);
    snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Couldn't turn alerts on (code %d)", writeStatus);
  }
}

int onConfigWritten(uint16_t connection, const struct ble_gatt_error* error, struct ble_gatt_attr* attribute, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "subscribe")) return 0;
  uint16_t configHandle = (uint16_t)(uintptr_t)argument;
  if (error->status != 0) {
    logf(LEVEL_ERROR, "PAGER", "subscribe to %s (handle %u) failed (%d)", configHandle == ancsDataConfigHandle ? "Data Source" : "Notification Source",
         configHandle, error->status);
    describeSubscribeFailure(configHandle == ancsDataConfigHandle, error->status, pagerLinkDetail, sizeof(pagerLinkDetail));
    return 0;
  }
  logf(LEVEL_INFO, "PAGER", "subscribed to %s", configHandle == ancsDataConfigHandle ? "Data Source" : "Notification Source");
  // Data Source first, then Notification Source (the phone then sends everything it has)
  if (configHandle == ancsDataConfigHandle && ancsNotifyConfigHandle) subscribeTo(ancsNotifyConfigHandle);
  else if (configHandle == ancsDataConfigHandle) {
    pagerLinkState = LINK_NO_ANCS;
    strcpy(pagerLinkDetail, "Phone sends no alert list. Re-pair");
    logf(LEVEL_ERROR, "PAGER", "Data Source subscribed, but there's no Notification Source settings descriptor");
  }
  else if (configHandle == ancsNotifyConfigHandle) {
    pagerLinkState = LINK_READY;
    pagerLinkDetail[0] = 0;
    logf(LEVEL_INFO, "PAGER", "CONNECTED, notifications on");
    {
      // the first request at connect time collided with the phone's own (status 554); ask again now that it is quiet
      struct ble_gap_upd_params wanted = {};
      wanted.itvl_min = 24; wanted.itvl_max = 40; wanted.latency = 0; wanted.supervision_timeout = 500;
      int updateStatus = ble_gap_update_params(pagerConnection, &wanted);
      if (updateStatus) logf(LEVEL_DEBUG, "PAGER", "link update request not sent (%d)", updateStatus);
    }
    sendNextDetailRequest();
    requestPhoneClock(connection);
  }
  return 0;
}

// Descriptors are searched one characteristic at a time: Notification Source
// first, then Data Source. (One search over the whole service is what broke
// before: NimBLE then reports the service start as every descriptor's owner.)
enum AncsDescriptorStep : uint8_t { SEARCH_NOTIFICATION_SOURCE = 1, SEARCH_DATA_SOURCE = 2 };
const char* ancsStepName(AncsDescriptorStep step) { return step == SEARCH_NOTIFICATION_SOURCE ? "Notification Source" : "Data Source"; }

void searchDescriptorsFor(uint16_t connection, AncsDescriptorStep step);

// Both searches are done: subscribe Data Source first, then Notification Source.
void finishDescriptorSearch() {
  logf(LEVEL_INFO, "PAGER", "settings descriptors: Notification Source %u, Data Source %u", ancsNotifyConfigHandle, ancsDataConfigHandle);
  if (ancsDataConfigHandle) subscribeTo(ancsDataConfigHandle);
  else if (ancsNotifyConfigHandle) {
    logf(LEVEL_WARN, "PAGER", "no Data Source settings: alerts will come without titles or text");
    subscribeTo(ancsNotifyConfigHandle);
  } else {
    pagerLinkState = LINK_NO_ANCS;
    strcpy(pagerLinkDetail, "Phone's alerts have no on-switch. Re-pair");
    logf(LEVEL_ERROR, "PAGER", "no settings descriptor (0x2902) for Notification Source or Data Source");
  }
}

void continueAfterDescriptorStep(uint16_t connection, AncsDescriptorStep step) {
  if (step == SEARCH_NOTIFICATION_SOURCE) searchDescriptorsFor(connection, SEARCH_DATA_SOURCE);
  else finishDescriptorSearch();
}

int onDescriptorFound(uint16_t connection, const struct ble_gatt_error* error, uint16_t characteristicValueHandle, const struct ble_gatt_dsc* descriptor, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "descriptor search")) return 0;
  AncsDescriptorStep step = (AncsDescriptorStep)(uintptr_t)argument;
  if (error->status == 0 && descriptor) {
    uint16_t descriptorUuid = ble_uuid_u16(&descriptor->uuid.u);
    if (isClientConfigDescriptor(descriptorUuid)) {
      // the step says whose search this is, so the reported owner handle doesn't matter
      if (step == SEARCH_NOTIFICATION_SOURCE) ancsNotifyConfigHandle = descriptor->handle;
      else ancsDataConfigHandle = descriptor->handle;
      logf(LEVEL_INFO, "PAGER", "%s settings descriptor at handle %u", ancsStepName(step), descriptor->handle);
    } else {
      logf(LEVEL_DEBUG, "PAGER", "%s: other descriptor 0x%04X at handle %u", ancsStepName(step), descriptorUuid, descriptor->handle);
    }
  } else if (error->status == BLE_HS_EDONE) {
    continueAfterDescriptorStep(connection, step);
  } else {
    logf(LEVEL_ERROR, "PAGER", "%s descriptor search failed (%d)", ancsStepName(step), error->status);
    continueAfterDescriptorStep(connection, step);
  }
  return 0;
}

void searchDescriptorsFor(uint16_t connection, AncsDescriptorStep step) {
  uint16_t valueHandle = step == SEARCH_NOTIFICATION_SOURCE ? ancsNotifyValueHandle : ancsDataValueHandle;
  AncsCharacteristicRecord target = { 0, 0 };
  for (int index = 0; index < ancsCharacteristicCount; ++index)
    if (ancsCharacteristics[index].valueHandle == valueHandle) target = ancsCharacteristics[index];
  if (target.valueHandle == 0) {
    logf(LEVEL_WARN, "PAGER", "phone has no %s characteristic", ancsStepName(step));
    continueAfterDescriptorStep(connection, step);
    return;
  }
  DescriptorSearchRange searchRange = descriptorRangeFor(target, ancsCharacteristics, ancsCharacteristicCount, ancsServiceEnd);
  if (!searchRange.valid) {
    logf(LEVEL_WARN, "PAGER", "%s (value %u) has no room for descriptors before handle %u", ancsStepName(step), target.valueHandle, ancsServiceEnd);
    continueAfterDescriptorStep(connection, step);
    return;
  }
  logf(LEVEL_INFO, "PAGER", "searching %s descriptors, handles %u-%u", ancsStepName(step), searchRange.firstHandle, searchRange.lastHandle);
  // NimBLE takes the characteristic's VALUE handle and starts looking right after it
  int searchStatus = ble_gattc_disc_all_dscs(connection, target.valueHandle, searchRange.lastHandle, onDescriptorFound, (void*)(uintptr_t)step);
  if (searchStatus != 0) {
    logf(LEVEL_ERROR, "PAGER", "couldn't search %s descriptors (%d)", ancsStepName(step), searchStatus);
    continueAfterDescriptorStep(connection, step);
  }
}

int onCharacteristicFound(uint16_t connection, const struct ble_gatt_error* error, const struct ble_gatt_chr* characteristic, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "characteristic search")) return 0;
  if (error->status == 0 && characteristic) {
    if (ancsCharacteristicCount < ANCS_MAX_CHARACTERISTICS)
      ancsCharacteristics[ancsCharacteristicCount++] = { characteristic->def_handle, characteristic->val_handle };
    else logf(LEVEL_WARN, "PAGER", "more than %d characteristics in ANCS, ignoring handle %u", ANCS_MAX_CHARACTERISTICS, characteristic->def_handle);
    const char* characteristicName = "other";
    if (ble_uuid_cmp(&characteristic->uuid.u, &ANCS_NOTIFY_UUID.u) == 0)  { ancsNotifyValueHandle = characteristic->val_handle; characteristicName = "Notification Source"; }
    if (ble_uuid_cmp(&characteristic->uuid.u, &ANCS_CONTROL_UUID.u) == 0) { ancsControlValueHandle = characteristic->val_handle; characteristicName = "Control Point"; }
    if (ble_uuid_cmp(&characteristic->uuid.u, &ANCS_DATA_UUID.u) == 0)    { ancsDataValueHandle = characteristic->val_handle; characteristicName = "Data Source"; }
    logf(LEVEL_INFO, "PAGER", "characteristic %s: declaration %u, value %u", characteristicName, characteristic->def_handle, characteristic->val_handle);
  } else if (error->status == BLE_HS_EDONE) {
    logf(LEVEL_INFO, "PAGER", "%d characteristics in ANCS (service %u-%u)", ancsCharacteristicCount, ancsServiceStart, ancsServiceEnd);
    searchDescriptorsFor(connection, SEARCH_NOTIFICATION_SOURCE);
  } else {
    logf(LEVEL_ERROR, "PAGER", "characteristic discovery failed (%d)", error->status);
    pagerLinkState = LINK_NO_ANCS;
    snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Couldn't read phone's alerts (code %d)", error->status);
  }
  return 0;
}

int onServiceFound(uint16_t connection, const struct ble_gatt_error* error, const struct ble_gatt_svc* service, void* argument) {
  if (!discoveryCallbackIsCurrent(connection, error->status, "service search")) return 0;
  if (error->status == 0 && service) { ancsServiceStart = service->start_handle; ancsServiceEnd = service->end_handle; }
  else if (error->status != BLE_HS_EDONE) {
    logf(LEVEL_ERROR, "PAGER", "service discovery failed (%d)", error->status);
    pagerLinkState = LINK_NO_ANCS; snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Couldn't search the phone (code %d)", error->status);
  }
  else if (error->status == BLE_HS_EDONE) {
    if (ancsServiceStart) ble_gattc_disc_all_chrs(connection, ancsServiceStart, ancsServiceEnd, onCharacteristicFound, nullptr);
    else {
      pagerLinkState = LINK_NO_ANCS;
      strcpy(pagerLinkDetail, "No iPhone notification service");
      logf(LEVEL_ERROR, "PAGER", "phone has no ANCS service");
      requestPhoneClock(connection);
    }
  }
  return 0;
}

void resetAncsHandles() {
  ancsServiceStart = ancsServiceEnd = 0;
  ancsNotifyValueHandle = ancsControlValueHandle = ancsDataValueHandle = 0;
  ancsNotifyConfigHandle = ancsDataConfigHandle = 0;
  ancsCharacteristicCount = 0;
  ancsDiscoveryStarted = false;
  portENTER_CRITICAL(&pagerLock);
  detailQueueCount = 0; detailRequestInFlight = false; dataSourceLength = 0;
  portEXIT_CRITICAL(&pagerLock);
}

int pagerGapEvent(struct ble_gap_event* event, void* argument) {
  switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (event->connect.status == 0) {
        logf(LEVEL_INFO, "PAGER", "phone connected (handle %d), pairing", event->connect.conn_handle);
        pagerConnection = event->connect.conn_handle;
        pagerLinkState = LINK_SECURING;
        strcpy(pagerLinkDetail, "Pairing...");
        resetAncsHandles();
        ble_gattc_exchange_mtu(pagerConnection, nullptr, nullptr);
        {
          // Wi-Fi radio on the same antenna (radio in Pager mode) can starve the link; a longer supervision timeout rides out the gaps
          struct ble_gap_conn_desc granted;
          if (ble_gap_conn_find(pagerConnection, &granted) == 0)
            logf(LEVEL_INFO, "PAGER", "link: interval %u.%u ms, latency %u, supervision timeout %u ms", (unsigned)(granted.conn_itvl * 5 / 4), (unsigned)(granted.conn_itvl * 5 % 4 * 25 / 10),
                 (unsigned)granted.conn_latency, (unsigned)(granted.supervision_timeout * 10));
          struct ble_gap_upd_params wanted = {};
          wanted.itvl_min = 24; wanted.itvl_max = 40; wanted.latency = 0; wanted.supervision_timeout = 500;   // 30-50 ms, 5 s
          int updateStatus = ble_gap_update_params(pagerConnection, &wanted);
          if (updateStatus) logf(LEVEL_DEBUG, "PAGER", "link update request not sent (%d)", updateStatus);
        }
        int securityStatus = ble_gap_security_initiate(pagerConnection);
        if (securityStatus) logf(LEVEL_ERROR, "PAGER", "couldn't start pairing (%d)", securityStatus);
      } else {
        logf(LEVEL_WARN, "PAGER", "connection attempt failed (%d)", event->connect.status);
        startPagerAdvertising();
      }
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      pagerConnection = BLE_HS_CONN_HANDLE_NONE;
      resetAncsHandles();
      describeDisconnect(event->disconnect.reason, pagerLinkDetail, sizeof(pagerLinkDetail));
      logf(LEVEL_WARN, "PAGER", "phone disconnected, reason %d (0x%X)", event->disconnect.reason, event->disconnect.reason);
      startPagerAdvertising();
      break;
    case BLE_GAP_EVENT_CONN_UPDATE:
      {
        struct ble_gap_conn_desc granted;
        if (ble_gap_conn_find(event->conn_update.conn_handle, &granted) == 0)
          logf(LEVEL_INFO, "PAGER", "link now: interval %u ms, latency %u, supervision timeout %u ms (status %d)", (unsigned)(granted.conn_itvl * 5 / 4), (unsigned)granted.conn_latency,
               (unsigned)(granted.supervision_timeout * 10), event->conn_update.status);
      }
      break;
    case BLE_GAP_EVENT_ENC_CHANGE:
      if (event->enc_change.status == 0) {
        if (ancsDiscoveryStarted) { logf(LEVEL_DEBUG, "PAGER", "encrypted again, discovery already running"); break; }
        ancsDiscoveryStarted = true;
        logf(LEVEL_INFO, "PAGER", "link encrypted, looking for ANCS");
        strcpy(pagerLinkDetail, "Looking for notifications...");
        {
          int searchStatus = ble_gattc_disc_svc_by_uuid(event->enc_change.conn_handle, &ANCS_SERVICE_UUID.u, onServiceFound, nullptr);
          if (searchStatus) {
            logf(LEVEL_ERROR, "PAGER", "couldn't start the service search (%d)", searchStatus);
            snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Couldn't search the phone (code %d)", searchStatus);
          }
        }
      } else {
        // the phone forgot us (or we forgot it): drop the old pairing and start over
        logf(LEVEL_ERROR, "PAGER", "pairing/encryption failed (%d), forgetting the old pairing", event->enc_change.status);
        struct ble_gap_conn_desc description;
        if (ble_gap_conn_find(event->enc_change.conn_handle, &description) == 0) ble_store_util_delete_peer(&description.peer_id_addr);
        snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Pairing failed. Forget DeckOS on the phone");
        ble_gap_terminate(event->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
      }
      break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
      struct ble_gap_conn_desc description;
      logf(LEVEL_WARN, "PAGER", "phone wants to pair again, dropping the old pairing");
      if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &description) == 0) ble_store_util_delete_peer(&description.peer_id_addr);
      return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_NOTIFY_RX: {
      if (!notifyPacketBuffer) break;
      uint8_t* packet = notifyPacketBuffer;
      int length = min((int)OS_MBUF_PKTLEN(event->notify_rx.om), NOTIFY_PACKET_BYTES);
      os_mbuf_copydata(event->notify_rx.om, 0, length, packet);
      if (event->notify_rx.attr_handle == ancsNotifyValueHandle) handleNotificationSource(packet, length);
      else if (event->notify_rx.attr_handle == ancsDataValueHandle) handleDataSource(packet, length);
      else logf(LEVEL_DEBUG, "PAGER", "notify on unknown handle %u (%d bytes)", event->notify_rx.attr_handle, length);
      break;
    }
    case BLE_GAP_EVENT_ADV_COMPLETE:
      if (pagerConnection == BLE_HS_CONN_HANDLE_NONE) startPagerAdvertising();
      break;
    default: break;
  }
  return 0;
}

void onPagerHostSynced() {
  int addressStatus = ble_hs_util_ensure_addr(0);
  if (addressStatus) logf(LEVEL_ERROR, "PAGER", "no Bluetooth address (%d)", addressStatus);
  addressStatus = ble_hs_id_infer_auto(0, &pagerOwnAddressType);
  if (addressStatus) logf(LEVEL_ERROR, "PAGER", "address type unknown (%d)", addressStatus);
  logf(LEVEL_INFO, "PAGER", "Bluetooth host ready, address type %d", pagerOwnAddressType);
  startPagerAdvertising();
}

void onPagerHostReset(int reason) {
  snprintf(pagerLinkDetail, sizeof(pagerLinkDetail), "Bluetooth restarted (code %d)", reason);
  logf(LEVEL_ERROR, "PAGER", "Bluetooth host reset, reason %d", reason);
}

void pagerHostTask(void* parameter) {
  watchTaskStack(xTaskGetCurrentTaskHandle(), "Bluetooth host", CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE);
  nimble_port_run();
  nimble_port_freertos_deinit();
}

bool startPagerBluetooth() {
  esp_err_t startStatus = nimble_port_init();
  if (startStatus != ESP_OK) {
    strcpy(pagerLinkDetail, "Bluetooth didn't start");
    logf(LEVEL_ERROR, "PAGER", "Bluetooth didn't start: %s, %s", esp_err_to_name(startStatus), memorySnapshot().c_str());
    return false;
  }
  logf(LEVEL_INFO, "PAGER", "Bluetooth started, %s", memorySnapshot().c_str());
  ble_hs_cfg.sync_cb = onPagerHostSynced;
  ble_hs_cfg.reset_cb = onPagerHostReset;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;   // no passkey to type: iPhone just asks "Pair?"
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_mitm = 0;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_svc_gap_device_name_set("DeckOS");
  ble_att_set_preferred_mtu(247);
  ble_store_config_init();       // pairings are kept in flash, so the phone reconnects on its own
  nimble_port_freertos_init(pagerHostTask);
  return true;
}

// ---------------------------------------------------------------- friendly app names
String friendlyAppName(const char* appIdentifier) {
  struct KnownApp { const char* identifier; const char* name; };
  static const KnownApp knownApps[] = {
    { "com.apple.MobileSMS", "Messages" }, { "com.apple.mobilephone", "Phone" }, { "com.apple.mobilemail", "Mail" },
    { "com.apple.mobilecal", "Calendar" }, { "com.apple.reminders", "Reminders" }, { "com.apple.facetime", "FaceTime" },
    { "com.apple.Passbook", "Wallet" }, { "com.apple.Health", "Health" }, { "com.apple.findmy", "Find My" },
    { "com.apple.Home", "Home" }, { "com.apple.shortcuts", "Shortcuts" }, { "com.apple.weather", "Weather" },
    { "com.google.Gmail", "Gmail" }, { "com.google.calendar", "G Calendar" }, { "com.tinyspeck.chatlyio", "Slack" },
    { "com.microsoft.Office.Outlook", "Outlook" }, { "com.microsoft.skype.teams", "Teams" }, { "net.whatsapp.WhatsApp", "WhatsApp" },
    { "com.facebook.Messenger", "Messenger" }, { "com.burbn.instagram", "Instagram" }, { "com.atebits.Tweetie2", "X" },
    { "com.amazon.Amazon", "Amazon" }, { "com.todoist.ios", "Todoist" }, { "com.spotify.client", "Spotify" },
    { "com.ubercab.UberClient", "Uber" }, { "com.venmo.touch", "Venmo" }, { "com.anthropic.claude", "Claude" },
    { "com.hammerandchisel.discord", "Discord" }, { "ph.telegra.Telegraph", "Telegram" }, { "com.ring.ring", "Ring" },
  };
  for (auto& app : knownApps) if (strcmp(appIdentifier, app.identifier) == 0) return app.name;
  // otherwise the last part of "com.company.AppName"
  const char* lastDot = strrchr(appIdentifier, '.');
  String name = lastDot ? String(lastDot + 1) : String(appIdentifier);
  return name.length() ? name : String("App");
}

// "20261127T160412" -> "4:04 PM" (or 16:04)
String phoneTimeText(const char* phoneDate) {
  if (strlen(phoneDate) < 13) return "";
  int hour = (phoneDate[9] - '0') * 10 + (phoneDate[10] - '0');
  int minute = (phoneDate[11] - '0') * 10 + (phoneDate[12] - '0');
  char text[10];
  if (use24HourClock) snprintf(text, sizeof(text), "%02d:%02d", hour, minute);
  else snprintf(text, sizeof(text), "%d:%02d %s", hour % 12 == 0 ? 12 : hour % 12, minute, hour < 12 ? "AM" : "PM");
  return text;
}

void setClockFromPhone(int year, int month, int day, int hour, int minute, int second, int fractions256, const char* source) {
  if (clockIsSet()) return;
  if (year < 2024 || year > 2999 || day < 1 || day > daysInMonth(year, month) || hour > 23 || minute > 59 || second > 59) {
    logf(LEVEL_WARN, "CLOCK", "%s returned an invalid date or time", source);
    return;
  }
  struct tm phoneTime = {};
  phoneTime.tm_year = year - 1900;
  phoneTime.tm_mon = month - 1;
  phoneTime.tm_mday = day;
  phoneTime.tm_hour = hour;
  phoneTime.tm_min = minute;
  phoneTime.tm_sec = second;
  phoneTime.tm_isdst = -1;
  // Both phone sources are local time. Use DeckOS's configured time zone.
  struct timeval now = { mktime(&phoneTime), fractions256 * 1000000L / 256 };
  if (now.tv_sec < FIRST_VALID_CLOCK_EPOCH || settimeofday(&now, nullptr) != 0) {
    logf(LEVEL_WARN, "CLOCK", "couldn't set time from %s", source);
    return;
  }
  logf(LEVEL_INFO, "CLOCK", "set from %s: %04d-%02d-%02d %02d:%02d:%02d", source, year, month, day, hour, minute, second);
}

void applyPhoneClock() {
  uint8_t packet[sizeof(phoneTimePacket)];
  portENTER_CRITICAL(&pagerLock);
  bool pending = phoneTimePending;
  if (pending) memcpy(packet, phoneTimePacket, sizeof(packet));
  phoneTimePending = false;
  portEXIT_CRITICAL(&pagerLock);
  if (!pending) return;
  int year = packet[0] | (packet[1] << 8);
  setClockFromPhone(year, packet[2], packet[3], packet[4], packet[5], packet[6], packet[8], "phone CTS");
}

// A notification timestamp is a fallback when the phone hasn't set the clock via CTS.
void setClockFromPhoneDate(const char* phoneDate) {
  if (clockIsSet() || strlen(phoneDate) != 15 || phoneDate[8] != 'T') return;
  for (int index = 0; index < 15; ++index)
    if (index != 8 && !isdigit((unsigned char)phoneDate[index])) return;
  auto twoDigits = [&](int at) { return (phoneDate[at] - '0') * 10 + (phoneDate[at + 1] - '0'); };
  setClockFromPhone(twoDigits(0) * 100 + twoDigits(2), twoDigits(4), twoDigits(6), twoDigits(9), twoDigits(11), twoDigits(13),
                    0, "notification timestamp");
}

// ---------------------------------------------------------------- sound and screen power
// ---------------------------------------------------------------- radio inside Pager mode
// Measured on the device: Bluetooth + Wi-Fi + a plain-http station fit (lowest free 22.7 KB, biggest block 14 KB, 0 underruns, phone link
// stayed up) only if (1) the SD card is closed while it plays (30 KB), (2) M5's speaker driver is ended (8.6 KB; the engine has its own),
// and (3) no station list stays in memory (~18 KB; only the one link is kept). https stations need ~40 KB more and are skipped.
bool pagerRadioOn = false;
char pagerRadioKey[24] = "";      // "CALL FREQ", the same key the Radio app saves as its last station
char pagerRadioLabel[16] = "";    // shown in the status bar
char pagerRadioUrl[168] = "";
char pagerRadioMessage[56] = "";  // why it stopped, shown on the list screen for a few seconds
uint32_t pagerRadioMessageUntilMs = 0;

void pagerRadioSay(const char* text) { snprintf(pagerRadioMessage, sizeof(pagerRadioMessage), "%s", text); pagerRadioMessageUntilMs = millis() + 6000; }

// Reads the station list, keeps the link of the http station `step` places from the current one (0 = the current one, or the next
// plain-http one after it), then frees the list and closes the card again. Needs the heap of a quiet moment (the engine stopped).
bool pagerRadioPickStation(int step) {
  if (!mountSdCard()) { logf(LEVEL_WARN, "PAGER", "radio: no SD card, using the built-in stations"); }
  loadRadioStations();
  int stationCount = (int)radioStations.size(), index = 0;
  if (!pagerRadioKey[0]) {
    Preferences radioSettings;
    if (radioSettings.begin("dg_radio", true)) { snprintf(pagerRadioKey, sizeof(pagerRadioKey), "%s", radioSettings.getString("lastStation", "").c_str()); radioSettings.end(); }
  }
  for (int candidate = 0; candidate < stationCount; ++candidate) if (stationKey(radioStations[candidate]) == pagerRadioKey) { index = candidate; break; }
  int direction = step < 0 ? -1 : 1;
  if (step != 0 && stationCount) index = (index + direction + stationCount) % stationCount;
  bool found = false;
  for (int tries = 0; tries < stationCount; ++tries) {
    if (radioStations[index].streamUrl.startsWith("http://") && radioStations[index].streamUrl.length() < sizeof(pagerRadioUrl)) { found = true; break; }
    index = (index + direction + stationCount) % stationCount;
  }
  if (found) {
    const RadioStation& chosen = radioStations[index];
    snprintf(pagerRadioKey, sizeof(pagerRadioKey), "%s", stationKey(chosen).c_str());
    snprintf(pagerRadioUrl, sizeof(pagerRadioUrl), "%s", chosen.streamUrl.c_str());
    bool hasFrequency = chosen.frequency.length() && !chosen.frequency.startsWith("0.0");
    snprintf(pagerRadioLabel, sizeof(pagerRadioLabel), "%s", hasFrequency ? (chosen.callSign + " " + chosen.frequency).c_str() : chosen.callSign.c_str());
    snprintf(backgroundRadioLabel, sizeof(backgroundRadioLabel), "R %.5s", chosen.callSign.c_str());
    Preferences radioSettings;
    if (radioSettings.begin("dg_radio", false)) { radioSettings.putString("lastStation", pagerRadioKey); radioSettings.end(); }
  }
  radioStations.clear();
  SD.end();   // the card's driver holds ~30 KB that the stream needs
  if (!found) pagerRadioSay("No plain-http station in the list");
  return found;
}

bool pagerRadioPlayChosenStation() {
  if (!startAudioEngine()) { pagerRadioSay("Not enough memory to start the radio"); return false; }
  requestAudio(AUDIO_REQUEST_STREAM, pagerRadioUrl);
  logf(LEVEL_INFO, "PAGER", "radio: %s (%s)", pagerRadioLabel, memorySnapshot().c_str());
  return true;
}

void pagerRadioStop() {
  stopAudioEngine();
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  setCpuFrequencyMhz(80);
  backgroundRadioLabel[0] = 0;
  pagerRadioOn = false;
  mountSdCard();
  M5Cardputer.Speaker.begin();
  logf(LEVEL_INFO, "PAGER", "radio off (%s)", memorySnapshot().c_str());
}

bool pagerRadioStart() {
  if (!savedWifiName.length()) { pagerRadioSay("No Wi-Fi saved (see SETTINGS)"); return false; }
  clearScreen(); drawStatusBar("PAGER"); drawMessagePanel("RADIO", "Joining Wi-Fi...", "DEL cancels", false); presentFrame();
  if (!pagerRadioPickStation(0)) { mountSdCard(); return false; }
  M5Cardputer.Speaker.end();
  for (uint32_t waited = 0; M5Cardputer.Speaker.isRunning() && waited < 500; waited += 10) delay(10);
  setCpuFrequencyMhz(240);
  startWifiConnection();
  uint32_t startedMs = millis();
  bool cancelled = false;
  while (WiFi.status() != WL_CONNECTED && millis() - startedMs < 15000 && !cancelled) {
    M5Cardputer.update();
    serviceBackgroundTasks();
    KeyPress pressed = readNavigationKey();
    if (pressed.any && (pressed.back || pressed.typedCharacter == '`')) cancelled = true;
    delay(60);
  }
  if (WiFi.status() != WL_CONNECTED) { pagerRadioStop(); pagerRadioSay(cancelled ? "Radio cancelled" : "Couldn't join Wi-Fi"); return false; }
  esp_coex_preference_set(ESP_COEX_PREFER_BT);   // the phone link wins when Wi-Fi and Bluetooth want the antenna at once
  if (!pagerRadioPlayChosenStation()) { pagerRadioStop(); return false; }
  pagerRadioOn = true;
  return true;
}

// Next or previous station: the engine stops first so the card's 30 KB fits for a moment, then plays again (about 2 s of silence).
void pagerRadioTune(int step) {
  stopAudioEngine();
  if (!pagerRadioPickStation(step) || !pagerRadioPlayChosenStation()) pagerRadioStop();
}

// The history file on the card (newest part kept), skipped while the radio has the card closed.
void appendPagerHistory(const PagerNotification& notification) {
  if (pagerRadioOn) return;
  static const char* HISTORY_PATH = "/deckos/pager-history.txt";
  static const size_t HISTORY_MAX_BYTES = 24 * 1024, HISTORY_KEEP_BYTES = 16 * 1024;
  char dateText[24], lineText[330];
  pagerHistoryDateText(notification.phoneDate, dateText, sizeof(dateText));
  pagerHistoryFormatLine(lineText, sizeof(lineText), dateText, notification.appIdentifier, notification.title, notification.message);
  File history = SD.open(HISTORY_PATH, FILE_APPEND);
  if (!history) return;
  size_t newSize = history.size() + strlen(lineText);
  history.print(lineText);
  history.close();
  if (newSize <= HISTORY_MAX_BYTES) return;
  char* everything = (char*)malloc(newSize + 1);
  if (!everything) return;
  File readBack = SD.open(HISTORY_PATH, FILE_READ);
  size_t length = readBack ? readBack.read((uint8_t*)everything, newSize) : 0;
  if (readBack) readBack.close();
  if (length > 0) {
    everything[length] = 0;
    size_t keepFrom = pagerHistoryKeepFrom(everything, length, HISTORY_KEEP_BYTES);
    saveCardFile(HISTORY_PATH, everything + keepFrom, length - keepFrom);
  }
  free(everything);
}

// Every new notification goes into the history once, oldest first, also when several arrive together and only the last one dings.
void servicePagerHistory() {
  PagerNotification notification;
  bool found = false;
  portENTER_CRITICAL(&pagerLock);
  for (int index = pagerNotificationCount - 1; index >= 0 && !found; --index)
    if (pagerNotifications[index].forHistory && pagerNotifications[index].detailsLoaded) {
      notification = pagerNotifications[index];
      pagerNotifications[index].forHistory = false;
      found = true;
    }
  portEXIT_CRITICAL(&pagerLock);
  if (found) appendPagerHistory(notification);
}

bool pagerQuietNow() {
  struct tm timeNow;
  return readLocalTime(timeNow) && pagerIsQuietTime(pagerQuietHoursOn, timeNow.tm_hour * 60 + timeNow.tm_min, pagerQuietStartMinute, pagerQuietEndMinute);
}

// Messages, mail, calendar and everything else sound different; a call always rings (quiet hours only mute the others).
ChimeSound pagerChimeForApp(const char* appIdentifier, bool isCall) {
  switch (pagerSoundGroupForApp(appIdentifier, isCall)) {
    case PAGER_SOUND_CALL: return CHIME_CALL;
    case PAGER_SOUND_MAIL: return CHIME_ALARM_GENTLE;
    case PAGER_SOUND_CALENDAR: return CHIME_ALARM_BRIGHT;
    case PAGER_SOUND_OTHER: return CHIME_BLIP;
    default: return CHIME_PAGER;
  }
}

void playPagerDing(bool isCall, const char* appIdentifier = "") {
  if (pagerDingVolume == 0) return;
  if (!isCall && pagerQuietNow()) { logf(LEVEL_INFO, "PAGER", "quiet hours: no ding"); return; }
  // With the radio on, the engine owns the speaker: hand it over the way an alarm does (the station closes and reopens by itself after)
  bool radioHasSpeaker = pagerRadioOn && audioEngineRunning();
  if (radioHasSpeaker) {
    holdAudioForAlert.store(true);
    for (uint32_t waited = 0; !audioQuietForAlert.load() && waited < 2500; waited += 10) delay(10);
    if (!M5Cardputer.Speaker.begin()) { holdAudioForAlert.store(false); return; }
  }
  M5Cardputer.Speaker.setVolume(pagerDingVolume);
  playChime(pagerChimeForApp(appIdentifier, isCall), true);   // chime.h: PAGER is a blip into a two-note bell
  if (radioHasSpeaker) { M5Cardputer.Speaker.end(); holdAudioForAlert.store(false); }
}

bool pagerScreenAwake = true;
void pagerScreenSleep() {
  if (!pagerScreenAwake) return;
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Display.sleep();
  pagerScreenAwake = false;
}
void pagerScreenWake() {
  if (pagerScreenAwake) return;
  M5Cardputer.Display.wakeup();
  M5Cardputer.Display.setBrightness(screenBrightness);
  pagerScreenAwake = true;
}

// ---------------------------------------------------------------- drawing
void drawWrappedText(const String& text, int left, int top, int width, int bottom, int lineHeight) {
  String remaining = text;
  remaining.replace("\n", " ");
  int lineTop = top;
  while (remaining.length() && lineTop + lineHeight <= bottom) {
    int cut = remaining.length();
    while (cut > 1 && screenCanvas.textWidth(remaining.substring(0, cut)) > width) {
      int space = remaining.lastIndexOf(' ', cut - 1);
      cut = space > 0 ? space : cut - 1;
    }
    bool lastLine = lineTop + 2 * lineHeight > bottom;
    String line = remaining.substring(0, cut);
    remaining = remaining.substring(cut); remaining.trim();
    if (lastLine && remaining.length()) line = fitTextToWidth(line + " " + remaining, width);
    screenCanvas.drawString(line, left, lineTop);
    lineTop += lineHeight;
  }
}

uint16_t categoryColor(uint8_t category) {
  switch (category) {
    case ANCS_INCOMING_CALL: return theme.good;
    case ANCS_MISSED_CALL: case ANCS_VOICEMAIL: return theme.alert;
    case ANCS_SOCIAL: return theme.info;
    case ANCS_SCHEDULE: return theme.accent;
    case ANCS_EMAIL: return theme.bright;
    default: return theme.normal;
  }
}

String pagerLinkText() {
  switch (pagerLinkState) {
    case LINK_STARTING: return "STARTING";
    case LINK_WAITING:  return "WAITING FOR IPHONE";
    case LINK_SECURING: return "PAIRING";
    case LINK_READY:    return "CONNECTED";
    default:            return "NOT AN IPHONE?";
  }
}

void drawPagerStatusLine() {
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  bool ready = pagerLinkState == LINK_READY;
  screenCanvas.fillCircle(6, STATUS_BAR_HEIGHT + 7, 3, ready ? theme.good : ((millis() / 500) % 2 ? theme.accent : theme.dark));
  screenCanvas.setTextColor(ready ? theme.good : theme.accent);
  screenCanvas.drawString(pagerLinkText(), 13, STATUS_BAR_HEIGHT + 3);
  screenCanvas.setTextDatum(top_right);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("DING " + (pagerDingVolume ? String(pagerDingVolume * 100 / 255) + "%" : String("OFF")), SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 3);
}

// One notification, big, for when it just came in.
void drawPagerAlertCard(const PagerNotification& notification) {
  clearScreen();
  drawStatusBar("PAGER");
  uint16_t color = categoryColor(notification.category);
  bool isCall = notification.category == ANCS_INCOMING_CALL;
  int cardTop = STATUS_BAR_HEIGHT + 3;
  screenCanvas.drawRect(2, cardTop, SCREEN_WIDTH - 4, CONTENT_BOTTOM - cardTop - 1, color);
  screenCanvas.fillRect(2, cardTop, SCREEN_WIDTH - 4, 15, color);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_left);
  screenCanvas.setTextColor(theme.background);
  screenCanvas.drawString(friendlyAppName(notification.appIdentifier), 7, cardTop + 8);
  screenCanvas.setTextDatum(middle_right);
  screenCanvas.drawString(isCall ? String("INCOMING CALL") : phoneTimeText(notification.phoneDate), SCREEN_WIDTH - 7, cardTop + 8);
  screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(fitTextToWidth(strlen(notification.title) ? notification.title : ancsCategoryNames[notification.category % 12], SCREEN_WIDTH - 14), 7, cardTop + 19);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.normal);
  drawWrappedText(notification.message, 7, cardTop + 40, SCREEN_WIDTH - 14, isCall ? CONTENT_BOTTOM - 20 : CONTENT_BOTTOM - 3, 13);
  if (isCall) {   // a ringing phone is no time to look up the keys: they're on the card
    screenCanvas.setFont(FONT_SMALL);
    int x = 8;
    x += drawHintCap("OK", x, CONTENT_BOTTOM - 11) + 3; screenCanvas.setTextColor(theme.good); screenCanvas.drawString("answer", x, CONTENT_BOTTOM - 11); x += screenCanvas.textWidth("answer") + 12;
    x += drawHintCap("DEL", x, CONTENT_BOTTOM - 11) + 3; screenCanvas.setTextColor(theme.alert); screenCanvas.drawString("decline", x, CONTENT_BOTTOM - 11);
  }
  if (isCall) drawHintBar("OK answer  DEL decline  other: list");
  else drawHintBar((notification.flags & ANCS_FLAG_NEGATIVE_ACTION) ? "DEL clear on phone  other: list" : "Any key: list");
}

void drawPagerList(int selectedIndex, int firstVisibleIndex) {
  clearScreen();
  drawStatusBar("PAGER");
  drawPagerStatusLine();
  int listTop = STATUS_BAR_HEIGHT + 15;
  const int rowHeight = 26, visibleRows = 3;
  portENTER_CRITICAL(&pagerLock);
  int count = pagerNotificationCount;
  PagerNotification visible[visibleRows];
  int visibleCount = 0;
  for (int row = 0; row < visibleRows && firstVisibleIndex + row < count; ++row) visible[visibleCount++] = pagerNotifications[firstVisibleIndex + row];
  portEXIT_CRITICAL(&pagerLock);

  if (count == 0) {
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(top_left);
    if (pagerLinkState == LINK_READY) {
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString("No notifications. All clear.", 8, listTop + 6);
    } else {
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString("First time? On your iPhone:", 8, listTop + 2);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.drawString("1. Settings, Bluetooth: DeckOS", 8, listTop + 18);
      screenCanvas.drawString("2. Pair, then Allow notifications", 8, listTop + 29);
      screenCanvas.drawString("After that it reconnects by itself.", 8, listTop + 40);
      screenCanvas.setTextColor(theme.alert);
      if (strlen(pagerLinkDetail)) screenCanvas.drawString(fitTextToWidth(pagerLinkDetail, SCREEN_WIDTH - 16), 8, listTop + 54);
    }
  }
  for (int row = 0; row < visibleCount; ++row) {
    const PagerNotification& notification = visible[row];
    int rowY = listTop + row * rowHeight;
    bool selected = firstVisibleIndex + row == selectedIndex;
    if (selected) screenCanvas.fillRect(2, rowY, SCREEN_WIDTH - 8, rowHeight - 1, theme.dark);
    screenCanvas.fillRect(2, rowY, 3, rowHeight - 1, categoryColor(notification.category));
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.accent);
    String appName = notification.detailsLoaded ? friendlyAppName(notification.appIdentifier) : String(ancsCategoryNames[notification.category % 12]);
    screenCanvas.drawString(appName, 9, rowY + 1);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString(phoneTimeText(notification.phoneDate), SCREEN_WIDTH - 10, rowY + 1);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
    String line = notification.detailsLoaded ? String(notification.title) + (strlen(notification.message) ? String(": ") + notification.message : String("")) : String("loading...");
    line.replace("\n", " ");
    screenCanvas.drawString(fitTextToWidth(line, SCREEN_WIDTH - 20), 9, rowY + 11);
  }
  if (count > visibleRows) {
    int trackTop = listTop, trackHeight = visibleRows * rowHeight;
    int thumbHeight = max(6, trackHeight * visibleRows / count);
    int thumbTop = trackTop + (trackHeight - thumbHeight) * firstVisibleIndex / max(1, count - visibleRows);
    screenCanvas.fillRect(SCREEN_WIDTH - 4, thumbTop, 3, thumbHeight, theme.dim);
  }
  if (pagerRadioMessageUntilMs && (int32_t)(millis() - pagerRadioMessageUntilMs) < 0) drawToast(pagerRadioMessage);
  if (pagerRadioOn) drawHintBarPages("R radio off  [ ] station  -= volume", "OK open  DEL clear  ESC exit");
  else drawHintBarPages("OK open  DEL clear  ESC exit", "R radio  -= ding  T test  S sleep");
}

// ---------------------------------------------------------------- the app
void runPagerApp() {
  // Normal boot: explain and restart into pager mode.
  if (!bootedIntoPagerMode()) {
    // ENT = pager mode, K = keyboard mode (a separate mode with its own Bluetooth name), ` = cancel
    swallowHeldKey = false;
    for (;;) {
      M5Cardputer.update();
      KeyPress choice = readNavigationKey();
      char letter = choice.typedCharacter;
      bool pager = choice.enter || letter == 'y' || letter == 'Y', keyboard = letter == 'k' || letter == 'K';
      if (choice.back || letter == 'n' || letter == 'N') return;
      if (pager || keyboard) {
        clearScreen(); drawStatusBar("PAGER");
        drawMessagePanel(pager ? "PAGER MODE" : "KEYBOARD MODE", "Restarting...", "", false); presentFrame();
        if (pager) restartIntoPagerMode(); else restartIntoKeyboardMode();
      }
      clearScreen(); drawStatusBar("PAGER");
      drawMessagePanel("PAGER", "OK = iPhone notifications", "K = Bluetooth keyboard", false);
      drawHintBar("OK pager   K keyboard   ESC cancel");
      presentFrame(); waitForNextFrame();
    }
  }
}

#ifdef DECKOS_TEST_BUILD
void runStreamUrlSelfTest(const String& url, bool requireHttps, void (*describeExtras)(char* text, size_t capacity));   // engine_selftests.h
// Test: writes <count> made-up notifications through the real history writer, then reports the file (deckos:pagerfake 400)
void handlePagerFakeNotifications(const char* arguments) {
  int count = constrain(atoi(arguments), 1, 2000);
  uint32_t startedMs = millis();
  for (int number = 1; number <= count; ++number) {
    PagerNotification fake;
    memset(&fake, 0, sizeof(fake));
    snprintf(fake.appIdentifier, sizeof(fake.appIdentifier), "com.apple.MobileSMS");
    snprintf(fake.title, sizeof(fake.title), "Test sender %d", number);
    snprintf(fake.message, sizeof(fake.message), "Made-up notification number %d with some more words so the line is a realistic length", number);
    snprintf(fake.phoneDate, sizeof(fake.phoneDate), "20261202T%02d%02d00", (number / 60) % 24, number % 60);
    appendPagerHistory(fake);
  }
  File history = SD.open("/deckos/pager-history.txt", FILE_READ);
  size_t size = history ? history.size() : 0;
  String lastLine = "";
  if (history && size > 120) { history.seek(size - 120); history.readStringUntil('\n'); lastLine = history.readString(); lastLine.trim(); }
  String firstLine = history ? (history.seek(0), history.readStringUntil('\n')) : String("");
  if (history) history.close();
  reportSerialResult(currentSerialTestName(), size > 0 && size <= 24 * 1024, "%d writes in %lu ms, file %u bytes (limit 24576); first: %.60s | last: %.60s", count, (unsigned long)(millis() - startedMs), (unsigned)size, firstLine.c_str(), lastLine.c_str());
}

// H5 experiment: play a stream by URL (no station list in memory) while the phone link is up: deckos:pagerstream <url>
void describePagerLinkForTest(char* text, size_t capacity) {
  snprintf(text, capacity, " | phone link %s, %d notifications", (pagerConnection != BLE_HS_CONN_HANDLE_NONE && pagerLinkState == LINK_READY) ? "STILL UP" : "DOWN", (int)pagerNotificationCount);
}
void handlePagerStreamProbe(const char* arguments) {
  runStreamUrlSelfTest(String(arguments), strncmp(arguments, "https://", 8) == 0, describePagerLinkForTest);
}

// H5 experiment: in Pager mode, bring Wi-Fi up next to the running Bluetooth link (deckos:pagerwifi), so the PC can start a
// station with deckos:selftest_stream and measure the memory and the underruns of both together.
void handlePagerWifiProbe(const char* arguments) {
  uint32_t freeBefore = ESP.getFreeHeap(), biggestBefore = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  setCpuFrequencyMhz(240);
  char tuning_note[96] = "default Wi-Fi settings";
  if (strstr(arguments, "tuned")) {
    // our own esp_wifi_init() before the Arduino core's (which then sees Wi-Fi already initialised)
    Network.begin();
    wifi_init_config_t tuned_config = WIFI_INIT_CONFIG_DEFAULT();
    tuned_config.static_tx_buf_num = 0; tuned_config.dynamic_tx_buf_num = 12; tuned_config.tx_buf_type = 1; tuned_config.cache_tx_buf_num = 4;
    tuned_config.static_rx_buf_num = 4; tuned_config.dynamic_rx_buf_num = 12;
    tuned_config.ampdu_rx_enable = 0; tuned_config.ampdu_tx_enable = 0; tuned_config.amsdu_tx_enable = 0;
    tuned_config.mgmt_sbuf_num = 8; tuned_config.rx_mgmt_buf_num = 2;
    esp_err_t tuned_status = esp_wifi_init(&tuned_config);
    snprintf(tuning_note, sizeof(tuning_note), "tuned init %s, free %lu", esp_err_to_name(tuned_status), (unsigned long)ESP.getFreeHeap());
  }
  if (strstr(arguments, "nosd")) {   // a pager that also plays radio would not need the card (its log is only for debugging)
    uint32_t freeWithCard = ESP.getFreeHeap();
    flushLogToSd();
    SD.end();
    snprintf(tuning_note + strlen(tuning_note), sizeof(tuning_note) - strlen(tuning_note), ", SD closed freed %ld", (long)ESP.getFreeHeap() - (long)freeWithCard);
  }
  if (strstr(arguments, "nospeaker")) {   // the engine has its own I2S output, so M5's speaker driver is dead weight here
    uint32_t freeWithSpeaker = ESP.getFreeHeap();
    M5Cardputer.Speaker.end();
    for (uint32_t waited = 0; M5Cardputer.Speaker.isRunning() && waited < 500; waited += 10) delay(10);
    delay(100);
    snprintf(tuning_note + strlen(tuning_note), sizeof(tuning_note) - strlen(tuning_note), ", speaker driver freed %ld", (long)ESP.getFreeHeap() - (long)freeWithSpeaker);
  }
  startWifiConnection();
  uint32_t startedMs = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startedMs < 15000) { delay(100); }
  bool connected = WiFi.status() == WL_CONNECTED;
  reportSerialResult(currentSerialTestName(), connected, "wifi %s in %lu ms (%s), bluetooth on: free %lu -> %lu, biggest %lu -> %lu",
                     connected ? "joined" : "NOT joined", (unsigned long)(millis() - startedMs), tuning_note, (unsigned long)freeBefore,
                     (unsigned long)ESP.getFreeHeap(), (unsigned long)biggestBefore, (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

#endif   // DECKOS_TEST_BUILD

// Runs instead of the normal menu after a pager-mode restart. Never returns.
void runPagerModeForever() {
  loadPagerSettings();
  pagerNotifications = (PagerNotification*)calloc(PAGER_MAX_KEPT, sizeof(PagerNotification));
  // these two only matter here, so normal mode doesn't carry them (they were 608 bytes of static RAM)
  detailQueue = (uint32_t*)calloc(PAGER_QUEUE_SIZE, sizeof(uint32_t));
  dataSourceBuffer = (uint8_t*)calloc(DATA_SOURCE_BUFFER_BYTES, 1);
  notifyPacketBuffer = (uint8_t*)calloc(NOTIFY_PACKET_BYTES, 1);
  if (!pagerNotifications || !detailQueue || !dataSourceBuffer || !notifyPacketBuffer) {
    logf(LEVEL_ERROR, "PAGER", "not enough memory for the notification list (%s)", memorySnapshot().c_str());
    flushLogToSd();
    restartOutOfPagerMode();
  }
  WiFi.mode(WIFI_OFF);
  setCpuFrequencyMhz(80);   // plenty for this; saves power
  // Mount the card so the pager's log reaches /deckos/radio-log.txt too
  // (before, pager mode logged to USB serial only).
  bool pagerCardOk = mountSdCard();
  logf(LEVEL_INFO, "PAGER", "pager mode, SD %s, %s", pagerCardOk ? "ok" : "not found", memorySnapshot().c_str());
  M5Cardputer.Speaker.begin();
  startPagerBluetooth();
#ifdef DECKOS_TEST_BUILD
  registerSerialCommand("pagerwifi", handlePagerWifiProbe);
  registerSerialCommand("pagerfake", handlePagerFakeNotifications);
  registerSerialCommand("pagerstream", handlePagerStreamProbe);
#endif

  int selectedIndex = 0, firstVisibleIndex = 0;
  bool showingAlertCard = false;
  uint32_t alertCardUid = 0;
  uint32_t lastActivityMs = millis();
  uint32_t previousAlertClosedAtMs = backgroundAlertClosedAtMs;
  uint32_t lastCallRingMs = 0;
  bool dingVolumeChanged = false;
  const uint32_t ALERT_SHOW_MS = 9000;
  bool pagerDimmed = false;
  wakeForBackgroundAlert = pagerScreenWake;

  for (;;) {
    applyPhoneClock();
    serviceBackgroundTasks();
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    uint32_t now = millis();
    if (backgroundAlertClosedAtMs != previousAlertClosedAtMs) {
      previousAlertClosedAtMs = backgroundAlertClosedAtMs;
      lastActivityMs = now;
    }

    servicePagerHistory();
    // a fresh notification: wake, ding, show it
    if (pagerWakeForNewAlert) {
      pagerWakeForNewAlert = false;
      alertCardUid = pagerNewestAlertUid;
      showingAlertCard = true;
      pagerScreenWake();
      lastActivityMs = now;
      portENTER_CRITICAL(&pagerLock);
      int slot = findNotificationSlot(alertCardUid);
      PagerNotification freshNotification;
      memset(&freshNotification, 0, sizeof(freshNotification));
      if (slot >= 0) { freshNotification = pagerNotifications[slot]; pagerNotifications[slot].forHistory = false; }
      portEXIT_CRITICAL(&pagerLock);
      setClockFromPhoneDate(freshNotification.phoneDate);
      if (slot >= 0 && freshNotification.forHistory) appendPagerHistory(freshNotification);
      playPagerDing(freshNotification.category == ANCS_INCOMING_CALL, freshNotification.appIdentifier);
      lastCallRingMs = now;
    }

    // look up the card's notification (it may have been removed on the phone)
    PagerNotification cardNotification;
    bool cardStillThere = false;
    if (showingAlertCard) {
      portENTER_CRITICAL(&pagerLock);
      int slot = findNotificationSlot(alertCardUid);
      if (slot >= 0) { cardNotification = pagerNotifications[slot]; cardStillThere = true; }
      portEXIT_CRITICAL(&pagerLock);
      if (!cardStillThere) showingAlertCard = false;
    }
    bool ringingCall = showingAlertCard && cardNotification.category == ANCS_INCOMING_CALL;
    if (ringingCall && now - lastCallRingMs > 2200) { lastCallRingMs = now; playPagerDing(true); lastActivityMs = now; }

    if (press.any) {
      lastActivityMs = now;
      if (!pagerScreenAwake) { pagerScreenWake(); press = KeyPress(); }   // first key only wakes the screen
    }
    if (press.any) {
      if (showingAlertCard) {
        if (ringingCall && press.enter) performNotificationAction(cardNotification.notificationUid, true);
        else if (press.back && (cardNotification.flags & ANCS_FLAG_NEGATIVE_ACTION)) performNotificationAction(cardNotification.notificationUid, false);
        showingAlertCard = false;
      } else {
        int count = pagerNotificationCount;
        char key = press.typedCharacter;
        if (press.up && selectedIndex > 0) selectedIndex--;
        if (press.down && selectedIndex < count - 1) selectedIndex++;
        if (press.enter && count) {
          portENTER_CRITICAL(&pagerLock);
          if (selectedIndex < pagerNotificationCount) { alertCardUid = pagerNotifications[selectedIndex].notificationUid; showingAlertCard = true; }
          portEXIT_CRITICAL(&pagerLock);
        }
        if (press.backspace && count && selectedIndex < count) {
          portENTER_CRITICAL(&pagerLock);
          PagerNotification chosen = pagerNotifications[selectedIndex];
          portEXIT_CRITICAL(&pagerLock);
          if (chosen.flags & ANCS_FLAG_NEGATIVE_ACTION) performNotificationAction(chosen.notificationUid, false);
        }
        if (key == 'r' || key == 'R') {
          if (pagerRadioOn) pagerRadioStop(); else pagerRadioStart();
          lastActivityMs = millis();
        }
        if (pagerRadioOn && (key == '[' || key == ']')) { pagerRadioTune(key == ']' ? 1 : -1); lastActivityMs = millis(); }
        if (pagerRadioOn && (key == '=' || key == '+' || key == '-' || key == '_')) { speakerVolume = constrain((int)speakerVolume + ((key == '=' || key == '+') ? 12 : -12), 0, 255); }
        else if (key == '=' || key == '+') { pagerDingVolume = min(255, pagerDingVolume + 25); dingVolumeChanged = true; playPagerDing(false); }
        if (key == '-' || key == '_') { pagerDingVolume = pagerDingVolume >= 25 ? pagerDingVolume - 25 : 0; dingVolumeChanged = true; playPagerDing(false); }
        if (key == 't' || key == 'T') playPagerDing(false);
        if (key == 's' || key == 'S') { if (dingVolumeChanged) { savePagerSettings(); dingVolumeChanged = false; } pagerScreenSleep(); }
        if (press.typedCharacter == '`' || press.escape) {
          if (dingVolumeChanged) savePagerSettings();
          clearScreen(); drawStatusBar("PAGER"); drawMessagePanel("LEAVING PAGER", "Restarting with Wi-Fi...", "", false); presentFrame();
          restartOutOfPagerMode();
        }
      }
    }
    if (pagerRadioOn && (audioConnectFailed || audioFinished) && !holdAudioForAlert.load()) {
      logf(LEVEL_WARN, "PAGER", "radio stopped: %s", audioLastInfo);
      pagerRadioStop();
      pagerRadioSay(audioConnectFailed ? "Station didn't play, radio off" : "Station ended, radio off");
    }
    if (selectedIndex >= pagerNotificationCount) selectedIndex = max(0, (int)pagerNotificationCount - 1);
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + 3) firstVisibleIndex = selectedIndex - 2;

    // go dark when nothing's happening
    uint32_t awakeLimit = showingAlertCard ? (ringingCall ? 60000 : ALERT_SHOW_MS) : screenOffSeconds * 1000UL;
    bool dim = pagerScreenAwake && saverSeconds && now - lastActivityMs >= saverSeconds * 1000UL;
    if (dim != pagerDimmed) {
      pagerDimmed = dim;
      if (pagerScreenAwake) M5Cardputer.Display.setBrightness(dim ? max(1, screenBrightness / 4) : screenBrightness);
    }
    if (pagerScreenAwake && awakeLimit && now - lastActivityMs >= awakeLimit) {
      if (dingVolumeChanged) { savePagerSettings(); dingVolumeChanged = false; }
      showingAlertCard = false;
      pagerScreenSleep();
    }

    if (pagerScreenAwake) {
      if (showingAlertCard) drawPagerAlertCard(cardNotification); else drawPagerList(selectedIndex, firstVisibleIndex);
      presentFrame();
      if (pagerDimmed) delay(40); else waitForNextFrame();
    } else {
      delay(60);   // asleep: just check the keys now and then
    }
    // a detail request that never got an answer shouldn't block the rest
    if (detailRequestInFlight && millis() - detailRequestSentMs > 4000) {
      logf(LEVEL_WARN, "PAGER", "no details for notification %lu after 4 s, moving on", (unsigned long)detailRequestUid);
      // the ding waits for the details; if they never come, ding anyway so a new alert isn't silent
      if (detailRequestUid == pagerNewestAlertUid) pagerWakeForNewAlert = true;
      portENTER_CRITICAL(&pagerLock); detailRequestInFlight = false; portEXIT_CRITICAL(&pagerLock);
      sendNextDetailRequest();
    }
  }
}
