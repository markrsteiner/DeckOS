// =====================================================================
//  Bluetooth keyboard, the Bluetooth side: a standard "HID over GATT" keyboard service (0x1812). Used only by
//  KEYBOARD MODE (app_keyboard.h), never by the Pager. The report builder is in hid_keyboard.h (PC-tested).
//  Raw NimBLE host API (no NimBLE-Arduino).
// =====================================================================
#pragma once
#include "hid_keyboard.h"
#include "host/ble_hs.h"
#include "host/ble_gatt.h"
#include "os/os_mbuf.h"

static uint16_t hidReportValueHandle = 0;      // filled in by NimBLE when the service is registered
static bool hidReportSubscribed = false;       // the phone turned notifications on for the key report
static uint8_t hidProtocolMode = 1;            // 1 = report protocol (what iOS uses), 0 = boot protocol

static const ble_uuid16_t hidServiceUuid        = BLE_UUID16_INIT(0x1812);
static const ble_uuid16_t hidInformationUuid    = BLE_UUID16_INIT(0x2A4A);
static const ble_uuid16_t hidReportMapUuid      = BLE_UUID16_INIT(0x2A4B);
static const ble_uuid16_t hidControlPointUuid   = BLE_UUID16_INIT(0x2A4C);
static const ble_uuid16_t hidReportUuid         = BLE_UUID16_INIT(0x2A4D);
static const ble_uuid16_t hidProtocolModeUuid   = BLE_UUID16_INIT(0x2A4E);
static const ble_uuid16_t hidReportReferenceUuid = BLE_UUID16_INIT(0x2908);

// One callback answers every read and write on the service; the UUID says which part is being asked.
static int hidAccessCallback(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt* context, void* argument) {
  uint16_t what = context->op == BLE_GATT_ACCESS_OP_READ_DSC || context->op == BLE_GATT_ACCESS_OP_WRITE_DSC ? ble_uuid_u16(context->dsc->uuid)
                                                                                                           : ble_uuid_u16(context->chr->uuid);
  bool reading = context->op == BLE_GATT_ACCESS_OP_READ_CHR || context->op == BLE_GATT_ACCESS_OP_READ_DSC;
  if (reading) {
    int status = 0;
    if (what == 0x2A4B) status = os_mbuf_append(context->om, HID_KEYBOARD_REPORT_MAP, sizeof(HID_KEYBOARD_REPORT_MAP));
    else if (what == 0x2A4A) { static const uint8_t information[4] = { 0x11, 0x01, 0x00, 0x02 }; status = os_mbuf_append(context->om, information, sizeof(information)); }   // HID 1.11, no country, normally connectable
    else if (what == 0x2A4D) { static const uint8_t noKeys[8] = {}; status = os_mbuf_append(context->om, noKeys, sizeof(noKeys)); }
    else if (what == 0x2908) { static const uint8_t reportReference[2] = { 0x00, 0x01 }; status = os_mbuf_append(context->om, reportReference, sizeof(reportReference)); }   // report id 0, input report
    else if (what == 0x2A4E) status = os_mbuf_append(context->om, &hidProtocolMode, 1);
    return status ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
  }
  if (what == 0x2A4E && OS_MBUF_PKTLEN(context->om) >= 1) os_mbuf_copydata(context->om, 0, 1, &hidProtocolMode);   // the phone picks the protocol
  return 0;   // the control point (suspend / resume) needs no action
}

static struct ble_gatt_dsc_def hidReportDescriptors[] = {
  { .uuid = &hidReportReferenceUuid.u, .att_flags = BLE_ATT_F_READ, .min_key_size = 0, .access_cb = hidAccessCallback, .arg = nullptr },
  {},
};

static struct ble_gatt_chr_def hidCharacteristics[] = {
  { .uuid = &hidInformationUuid.u, .access_cb = hidAccessCallback, .arg = nullptr, .descriptors = nullptr, .flags = BLE_GATT_CHR_F_READ, .min_key_size = 0, .val_handle = nullptr },
  { .uuid = &hidReportMapUuid.u, .access_cb = hidAccessCallback, .arg = nullptr, .descriptors = nullptr, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC, .min_key_size = 0, .val_handle = nullptr },
  { .uuid = &hidControlPointUuid.u, .access_cb = hidAccessCallback, .arg = nullptr, .descriptors = nullptr, .flags = BLE_GATT_CHR_F_WRITE_NO_RSP, .min_key_size = 0, .val_handle = nullptr },
  { .uuid = &hidReportUuid.u, .access_cb = hidAccessCallback, .arg = nullptr, .descriptors = hidReportDescriptors,
    .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY, .min_key_size = 0, .val_handle = &hidReportValueHandle },
  { .uuid = &hidProtocolModeUuid.u, .access_cb = hidAccessCallback, .arg = nullptr, .descriptors = nullptr, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP, .min_key_size = 0, .val_handle = nullptr },
  {},
};

static const struct ble_gatt_svc_def hidServiceTable[] = {
  { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &hidServiceUuid.u, .includes = nullptr, .characteristics = hidCharacteristics },
  {},
};

// Call after ble_svc_gatt_init() and before the host task starts.
static bool addHidKeyboardService() {
  int status = ble_gatts_count_cfg(hidServiceTable);
  if (status == 0) status = ble_gatts_add_svcs(hidServiceTable);
  return status == 0;
}

// One 8-byte key report to the phone. False when the phone isn't listening yet.
static bool sendHidKeyboardReport(uint16_t connection, const uint8_t report[8]) {
  if (!hidReportValueHandle || !hidReportSubscribed) return false;
  struct os_mbuf* packet = ble_hs_mbuf_from_flat(report, 8);
  if (!packet) return false;
  return ble_gatts_notify_custom(connection, hidReportValueHandle, packet) == 0;
}
