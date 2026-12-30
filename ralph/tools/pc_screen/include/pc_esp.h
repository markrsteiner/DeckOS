// The pretend chip: memory numbers, tasks, timers, sleep, sound, Bluetooth. Nothing here does real work except the tasks and
// timers, which run one after another in a fixed order (pc_tasks.cpp).
#pragma once
#include <Arduino.h>
typedef int esp_err_t; enum { ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_TIMEOUT = 0x107, ESP_ERR_NO_MEM = 0x101, ESP_ERR_INVALID_STATE = 0x103 }; inline const char* esp_err_to_name(esp_err_t) { return "pretend"; }
#define ESP_LOGE(...) ((void)0)
#define ESP_ARDUINO_VERSION_STR "pc"
enum { MALLOC_CAP_8BIT = 4, MALLOC_CAP_INTERNAL = 2048, MALLOC_CAP_DMA = 8, MALLOC_CAP_SPIRAM = 1024 };
namespace pc { inline size_t freeHeap = 120000, biggestBlock = 90000; }
inline size_t heap_caps_get_largest_free_block(uint32_t) { return pc::biggestBlock; } inline size_t heap_caps_get_free_size(uint32_t) { return pc::freeHeap; } inline uint32_t esp_get_minimum_free_heap_size() { return 60000; } inline uint32_t esp_get_free_heap_size() { return (uint32_t)pc::freeHeap; }
inline void* heap_caps_malloc(size_t n, uint32_t) { return malloc(n); } inline void* heap_caps_calloc(size_t c, size_t n, uint32_t) { return calloc(c, n); } inline void heap_caps_free(void* p) { free(p); }
struct PcEsp { uint32_t getFreeHeap() { return (uint32_t)pc::freeHeap; } uint32_t getHeapSize() { return 330000; } uint32_t getMinFreeHeap() { return 60000; } uint32_t getMaxAllocHeap() { return (uint32_t)pc::biggestBlock; } void restart() { throw pc::Stop(); } const char* getChipModel() { return "ESP32-S3"; } int getChipRevision() { return 2; } uint32_t getFlashChipSize() { return 8 << 20; } }; inline PcEsp ESP;
inline uint32_t getCpuFrequencyMhz() { return 240; } inline bool setCpuFrequencyMhz(uint32_t) { return true; }
inline uint32_t esp_random() { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
inline long random(long n) { return n > 0 ? (long)(esp_random() % (uint32_t)n) : 0; } inline long random(long a, long b) { return a + random(b - a); } inline void randomSeed(unsigned long) {}
enum esp_reset_reason_t { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO, ESP_RST_USB, ESP_RST_JTAG };
namespace pc { inline esp_reset_reason_t resetReason = ESP_RST_POWERON; } inline esp_reset_reason_t esp_reset_reason() { return pc::resetReason; } [[noreturn]] inline void esp_restart() { throw pc::Stop(); }
typedef void (*shutdown_handler_t)(); inline esp_err_t esp_register_shutdown_handler(shutdown_handler_t) { return ESP_OK; }
enum esp_mac_type_t { ESP_MAC_WIFI_STA, ESP_MAC_BT }; inline esp_err_t esp_read_mac(uint8_t* m, esp_mac_type_t) { for (int i = 0; i < 6; ++i) m[i] = (uint8_t)(2 + i); return ESP_OK; }
inline int64_t esp_timer_get_time() { return (int64_t)pc::nowUs; } inline uint64_t esp_rtc_get_time_us() { return pc::nowUs; }

// locks and tasks
struct portMUX_TYPE { int unused; };
#define portMUX_INITIALIZER_UNLOCKED { 0 }
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
#define portENTER_CRITICAL_ISR(x) ((void)(x))
#define portEXIT_CRITICAL_ISR(x) ((void)(x))
#define pdMS_TO_TICKS(x) (x)
enum { pdPASS = 1, pdFAIL = 0, pdTRUE = 1, pdFALSE = 0 };
#define portMAX_DELAY 0xffffffffu
#define CONFIG_ARDUINO_LOOP_STACK_SIZE 8192
#define CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE 5120
typedef void* TaskHandle_t; typedef int BaseType_t; typedef unsigned UBaseType_t; typedef uint32_t TickType_t;
BaseType_t xTaskCreatePinnedToCore(void (*run)(void*), const char* name, uint32_t stack, void* argument, unsigned priority, TaskHandle_t* handle, int core);
void vTaskDelete(TaskHandle_t); inline void vTaskDelay(uint32_t ticks) { delay(ticks ? ticks : 1); } inline void vTaskPrioritySet(TaskHandle_t, unsigned) {}
TaskHandle_t xTaskGetCurrentTaskHandle(); inline uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 8000; }
struct PcTimer; typedef PcTimer* esp_timer_handle_t; enum esp_timer_dispatch_t { ESP_TIMER_TASK };
struct esp_timer_create_args_t { void (*callback)(void*); void* arg; esp_timer_dispatch_t dispatch_method; const char* name; bool skip_unhandled_events; };
esp_err_t esp_timer_create(const esp_timer_create_args_t*, esp_timer_handle_t*); esp_err_t esp_timer_start_periodic(esp_timer_handle_t, uint64_t us); esp_err_t esp_timer_restart(esp_timer_handle_t, uint64_t us); esp_err_t esp_timer_stop(esp_timer_handle_t); esp_err_t esp_timer_delete(esp_timer_handle_t);

// pins, infrared, sleep
enum gpio_num_t { GPIO_NUM_NC = -1, GPIO_NUM_0 = 0, GPIO_NUM_46 = 46 }; enum gpio_mode_t { GPIO_MODE_INPUT, GPIO_MODE_OUTPUT }; enum gpio_drive_cap_t { GPIO_DRIVE_CAP_0, GPIO_DRIVE_CAP_1, GPIO_DRIVE_CAP_2, GPIO_DRIVE_CAP_3, GPIO_DRIVE_CAP_MAX };
enum { INPUT, OUTPUT, INPUT_PULLUP }; enum { LOW, HIGH };
inline void pinMode(int, int) {} inline int digitalRead(int) { return HIGH; } inline void digitalWrite(int, int) {} inline void gpio_set_direction(gpio_num_t, gpio_mode_t) {} inline void gpio_pullup_dis(gpio_num_t) {} inline void gpio_pulldown_dis(gpio_num_t) {} inline void gpio_set_drive_capability(gpio_num_t, gpio_drive_cap_t) {} inline void rtc_gpio_pullup_en(gpio_num_t) {} inline void rtc_gpio_pulldown_dis(gpio_num_t) {}
struct PcGpio { struct { uint32_t val = 0; } enable1; }; inline PcGpio GPIO;
struct rmt_data_t { uint32_t duration0 : 15, level0 : 1, duration1 : 15, level1 : 1; }; enum { RMT_RX_MODE, RMT_TX_MODE }; enum { RMT_MEM_NUM_BLOCKS_1 = 1 };
inline bool rmtInit(int, int, int, uint32_t) { return true; } inline bool rmtDeinit(int) { return true; } inline bool rmtSetCarrier(int, bool, bool, uint32_t, float) { return true; } inline bool rmtWrite(int, rmt_data_t*, size_t, uint32_t) { return true; }
enum esp_sleep_wakeup_cause_t { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_TIMER }; inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return ESP_SLEEP_WAKEUP_UNDEFINED; }
inline void esp_sleep_enable_timer_wakeup(uint64_t) {} inline void esp_sleep_enable_ext0_wakeup(gpio_num_t, int) {} [[noreturn]] inline void esp_deep_sleep_start() { throw pc::Stop(); }
struct esp_core_dump_summary_t { uint32_t exc_pc; char exc_task[16]; struct { uint32_t bt[16]; uint32_t depth; bool corrupted; } exc_bt_info; struct { uint32_t exc_cause, exc_vaddr; } ex_info; };
inline esp_err_t esp_core_dump_image_check() { return ESP_FAIL; } inline esp_err_t esp_core_dump_get_summary(esp_core_dump_summary_t*) { return ESP_FAIL; } inline void esp_core_dump_image_erase() {}
struct esp_partition_t { uint32_t size = 0x330000; char label[17] = "app1"; }; namespace pc { inline bool oneSlot = false; } inline const esp_partition_t* esp_ota_get_running_partition() { static esp_partition_t p{ 0x330000, "app0" }; return &p; } inline const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { static esp_partition_t p; return pc::oneSlot ? esp_ota_get_running_partition() : &p; }

// sound out: silent, but it takes as long as the real speaker would
typedef struct PcI2s* i2s_chan_handle_t; enum i2s_port_t { I2S_NUM_0, I2S_NUM_1 }; enum { I2S_ROLE_MASTER, I2S_DATA_BIT_WIDTH_16BIT = 16, I2S_SLOT_MODE_STEREO = 2 };
#define I2S_GPIO_UNUSED GPIO_NUM_NC
struct i2s_chan_config_t { int id, role; uint32_t dma_desc_num, dma_frame_num; bool auto_clear, auto_clear_after_cb; }; struct i2s_std_clk_config_t { uint32_t sample_rate_hz; }; struct i2s_std_slot_config_t { int bits, mode; };
struct i2s_std_gpio_config_t { gpio_num_t mclk, bclk, ws, dout, din; struct { bool mclk_inv, bclk_inv, ws_inv; } invert_flags; }; struct i2s_std_config_t { i2s_std_clk_config_t clk_cfg; i2s_std_slot_config_t slot_cfg; i2s_std_gpio_config_t gpio_cfg; };
struct i2s_event_data_t { void* data; size_t size; }; struct i2s_event_callbacks_t { bool (*on_recv)(i2s_chan_handle_t, i2s_event_data_t*, void*); bool (*on_recv_q_ovf)(i2s_chan_handle_t, i2s_event_data_t*, void*); bool (*on_sent)(i2s_chan_handle_t, i2s_event_data_t*, void*); bool (*on_send_q_ovf)(i2s_chan_handle_t, i2s_event_data_t*, void*); };
#define I2S_CHANNEL_DEFAULT_CONFIG(port, r) { port, r, 6, 240, false }
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) { (uint32_t)(rate) }
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(b, m) { b, m }
inline esp_err_t i2s_new_channel(const i2s_chan_config_t*, i2s_chan_handle_t* out, i2s_chan_handle_t* in) { if (out) *out = (i2s_chan_handle_t)8; if (in) *in = (i2s_chan_handle_t)16; return ESP_OK; } inline esp_err_t i2s_del_channel(i2s_chan_handle_t) { return ESP_OK; }
inline esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t*) { return ESP_OK; } inline esp_err_t i2s_channel_enable(i2s_chan_handle_t) { return ESP_OK; } inline esp_err_t i2s_channel_disable(i2s_chan_handle_t) { return ESP_OK; } inline esp_err_t i2s_channel_register_event_callback(i2s_chan_handle_t, const i2s_event_callbacks_t*, void*) { return ESP_OK; } inline esp_err_t i2s_channel_reconfig_std_clock(i2s_chan_handle_t, const i2s_std_clk_config_t*) { return ESP_OK; }
inline esp_err_t i2s_channel_write(i2s_chan_handle_t, const void*, size_t n, size_t* done, uint32_t) { static uint64_t emptyAtUs = 0; if (done) *done = n; emptyAtUs = std::max(emptyAtUs, pc::nowUs) + n / 4 * 1000000ull / 44100; if (emptyAtUs > pc::nowUs + 40000) pc::waitUntil(emptyAtUs - 40000); return ESP_OK; } inline esp_err_t i2s_channel_read(i2s_chan_handle_t, void* b, size_t n, size_t* done, uint32_t) { memset(b, 0, n); if (done) *done = n; return ESP_OK; }

// Bluetooth: the phone never answers
#include "pc_bluetooth.h"
