#pragma once
struct PcSpi { template <class... A> void begin(A...) {} void end() {} }; inline PcSpi SPI;
