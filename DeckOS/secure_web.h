// =====================================================================
//  The one kind of https connection DeckOS makes. It only goes through when the website proves who it is: its certificate has
//  to come from an authority in the list built into the chip's library (the one browsers use), be made out to this website,
//  and not have run out. Otherwise nothing is sent, and there is no fallback to an unchecked connection.
//  While the clock isn't set, the "run out" part can't be checked.
// =====================================================================
#pragma once
#include <NetworkClientSecure.h>
#include <mbedtls/platform.h>
#include "certificate_dates.h"

extern const uint8_t certificateListStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t certificateListEnd[] asm("_binary_x509_crt_bundle_end");

class SecureWebClient : public NetworkClientSecure {
public:
  bool refused = false;   // the last connect() reached the website, but it couldn't prove who it is

  // The library would wait up to 2 minutes for a slow website to prove who it is, with the screen standing still.
  SecureWebClient() { setHandshakeTimeout(12); }

  int connectTo(IPAddress address, uint16_t port, const char* host, int32_t timeoutMs) {
    refused = false;
    _timeout = timeoutMs;
    // Before every try: the library forgets the list each time a connection closes.
    setCACertBundle(certificateListStart, certificateListEnd - certificateListStart);
    if (!NetworkClientSecure::connect(address, port, host, nullptr, nullptr, nullptr)) {
      const int error = sslclient->last_error;
      refused = error == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED || error == MBEDTLS_ERR_X509_FATAL_ERROR;
      if (refused) logf(LEVEL_ERROR, "WEB", "refused: the website's certificate isn't right");
      else logf(LEVEL_WARN, "WEB", "https didn't connect: code %d, %luK free, biggest block %luK", error,   // -32512 = out of memory
                (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
      return 0;
    }
    const mbedtls_x509_crt* certificate = getPeerCertificate();
    const time_t clock = time(nullptr);
    const bool ranOut = certificate && certificateRanOut(clock > 1700000000 ? (uint32_t)clock : 0,
        utcSeconds(certificate->valid_to.year, certificate->valid_to.mon, certificate->valid_to.day,
                   certificate->valid_to.hour, certificate->valid_to.min, certificate->valid_to.sec));
    if (!certificate || ranOut) {
      refused = true;
      logf(LEVEL_ERROR, "WEB", "refused: the website's certificate %s", certificate ? "has run out (is the clock right?)" : "is missing");
      stop();
      return 0;
    }
    forgetCertificate();
    return 1;
  }

  // The ways HTTPClient connects.
  int connect(const char* host, uint16_t port, int32_t timeoutMs) override {
    IPAddress address;
    refused = false;
    return Network.hostByName(host, address) ? connectTo(address, port, host, timeoutMs) : 0;
  }
  int connect(const char* host, uint16_t port) override { return connect(host, port, _timeout); }
  // Without a name there is nothing to check the certificate against.
  int connect(IPAddress, uint16_t) override { return 0; }
  int connect(IPAddress, uint16_t, int32_t) override { return 0; }

private:
  void setInsecure() = delete;

  // The library keeps the website's certificates until the connection closes. They've been checked by now, and nothing
  // reads them again, so the sound gets that memory. (The library looks for "none kept" itself.)
  void forgetCertificate() {
    mbedtls_ssl_session* session = sslclient->ssl_ctx.MBEDTLS_PRIVATE(session);
    if (!session || !session->MBEDTLS_PRIVATE(peer_cert)) return;
    mbedtls_x509_crt_free(session->MBEDTLS_PRIVATE(peer_cert));
    mbedtls_free(session->MBEDTLS_PRIVATE(peer_cert));
    session->MBEDTLS_PRIVATE(peer_cert) = nullptr;
  }
};

static const char* const WEBSITE_NOT_VERIFIED = "Couldn't verify the website";
