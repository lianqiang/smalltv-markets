#pragma once

#include <Preferences.h>
#include <esp_system.h>
#include <mbedtls/oid.h>
#include <mbedtls/x509_crt.h>

// Keep the same device certificate across reboots and firmware updates.
struct Identity {
    uint16_t certSize, keySize;
    unsigned char cert[512], key[160];

    static int randomBytes(void *, unsigned char *out, size_t size) {
        esp_fill_random(out, size);
        return 0;
    }

    bool load(Preferences &store, const char *host) {
        if (store.isKey("identity")) {
            return store.getBytes("identity", this, sizeof(*this)) == sizeof(*this) &&
                   certSize && certSize <= sizeof(cert) && keySize && keySize <= sizeof(key);
        }
        mbedtls_pk_context pk;
        mbedtls_pk_init(&pk);
        mbedtls_x509write_cert crt;
        mbedtls_x509write_crt_init(&crt);
        mbedtls_mpi serial;
        mbedtls_mpi_init(&serial);
        bool ok = mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) == 0 &&
                  mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), randomBytes, nullptr) == 0;
        if (ok) {
            mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
            mbedtls_x509write_crt_set_subject_key(&crt, &pk);
            mbedtls_x509write_crt_set_issuer_key(&crt, &pk);
            String name = String("CN=") + host;
            // DER GeneralNames sequence with a single dNSName.
            size_t n = strlen(host);
            unsigned char san[48] = {0x30, uint8_t(n + 2), 0x82, uint8_t(n)};
            if (n <= sizeof(san) - 4) {
                memcpy(san + 4, host, n);
            }
            ok = n <= sizeof(san) - 4 &&
                 mbedtls_mpi_fill_random(&serial, 16, randomBytes, nullptr) == 0 &&
                 mbedtls_x509write_crt_set_serial(&crt, &serial) == 0 &&
                 mbedtls_x509write_crt_set_subject_name(&crt, name.c_str()) == 0 &&
                 mbedtls_x509write_crt_set_issuer_name(&crt, name.c_str()) == 0 &&
                 mbedtls_x509write_crt_set_validity(&crt, "20240101000000", "20491231235959") == 0 &&
                 mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1) == 0 &&
                 mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_SUBJECT_ALT_NAME,
                     MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san, n + 4) == 0;
        }
        if (ok) {
            // The DER writers fill their buffers from the end.
            int c = mbedtls_x509write_crt_der(&crt, cert, sizeof(cert), randomBytes, nullptr);
            int k = mbedtls_pk_write_key_der(&pk, key, sizeof(key));
            ok = c > 0 && k > 0;
            if (ok) {
                certSize = c;
                keySize = k;
                memmove(cert, cert + sizeof(cert) - c, c);
                memmove(key, key + sizeof(key) - k, k);
                ok = store.putBytes("identity", this, sizeof(*this)) == sizeof(*this);
            }
        }
        mbedtls_mpi_free(&serial);
        mbedtls_x509write_crt_free(&crt);
        mbedtls_pk_free(&pk);
        return ok;
    }
};
