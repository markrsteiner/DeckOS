// The real M5GFX drawing code (sprites, shapes, fonts), compiled for the PC. Used by the screen preview, never by DeckOS.
#include "lgfx/v1/LGFXBase.cpp"
#include "lgfx/v1/lgfx_fonts.cpp"
#include "lgfx/v1/lgfx_v1.cpp"
#define LGFX_V1_IMPLEMENTATION
#include "lgfx/v1/panel/Panel_Device.inl"
namespace lgfx { inline namespace v1 { void delay(unsigned long) {} void gpio_hi(uint32_t) {} void gpio_lo(uint32_t) {} void pinMode(int_fast16_t, pin_mode_t) {} } }   // no real pins here
