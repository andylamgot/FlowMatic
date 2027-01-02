#include "flowmatic/signaai.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
    fprintf(stderr, "usage: dump_encodings hash|sigproof|escrow|at|nqt|atcode ...\n");
}

int main(int argc, char **argv)
{
    fm_error err;
    if (argc < 2) {
        usage();
        return 1;
    }
    if (strcmp(argv[1], "hash") == 0) {
        fm_signaai_hashes hashes;
        const char *content = argc > 2 ? argv[2] : "";
        const char *sources = argc > 3 ? argv[3] : "";
        if (fm_signaai_hash_content(content, sources, &hashes, &err) != FM_OK) {
            fprintf(stderr, "%s\n", err.message);
            return 1;
        }
        printf("%s\n%s\n%s\n", hashes.content_hash, hashes.sources_hash, hashes.combined_hash);
        return 0;
    }
    if (strcmp(argv[1], "sigproof") == 0) {
        fm_signaai_hashes hashes;
        char msg[FM_SIGNAAI_MSG_MAX];
        const char *content = argc > 2 ? argv[2] : "";
        const char *sources = argc > 3 ? argv[3] : "";
        const char *label = argc > 4 ? argv[4] : "";
        if (fm_signaai_hash_content(content, sources, &hashes, &err) != FM_OK ||
            fm_signaai_build_sigproof(hashes.content_hash, hashes.sources_hash, label, msg, sizeof(msg), &err) != FM_OK) {
            fprintf(stderr, "%s\n", err.message);
            return 1;
        }
        printf("%s\n", msg);
        return 0;
    }
    if (strcmp(argv[1], "escrow") == 0 && argc > 2) {
        char msg[FM_SIGNAAI_MSG_MAX];
        if (strcmp(argv[2], "create") == 0) {
            if (fm_signaai_build_escrow_create(
                    argv[3],
                    argv[4],
                    (int64_t)strtoll(argv[5], NULL, 10),
                    argv[6],
                    (int64_t)strtoll(argv[7], NULL, 10),
                    argc > 8 ? argv[8] : "",
                    argc > 9 ? argv[9] : "",
                    msg,
                    sizeof(msg),
                    &err
                ) != FM_OK) {
                fprintf(stderr, "%s\n", err.message);
                return 1;
            }
        } else if (strcmp(argv[2], "fund") == 0) {
            fm_signaai_build_escrow_fund(argv[3], msg, sizeof(msg), &err);
        } else if (strcmp(argv[2], "submit") == 0) {
            fm_signaai_build_escrow_submit(argv[3], argv[4], argc > 5 ? argv[5] : "", msg, sizeof(msg), &err);
        } else if (strcmp(argv[2], "release") == 0) {
            fm_signaai_build_escrow_release(argv[3], argv[4], msg, sizeof(msg), &err);
        } else if (strcmp(argv[2], "refund") == 0) {
            fm_signaai_build_escrow_refund(argv[3], argv[4], msg, sizeof(msg), &err);
        } else if (strcmp(argv[2], "arbit") == 0) {
            fm_signaai_build_arbit_open(argv[3], argv[4], argv[5], msg, sizeof(msg), &err);
        } else {
            usage();
            return 1;
        }
        printf("%s\n", msg);
        return 0;
    }
    if (strcmp(argv[1], "at") == 0) {
        char data[FM_SIGNAAI_AT_DATA_HEX];
        char encoded[17];
        if (argc > 2 && strcmp(argv[2], "long") == 0) {
            fm_signaai_encode_long_le((int64_t)strtoll(argv[3], NULL, 10), encoded, &err);
            printf("%s\n", encoded);
            return 0;
        }
        if (fm_signaai_at_data_field(argv[2], (int64_t)strtoll(argv[3], NULL, 10), (int64_t)strtoll(argv[4], NULL, 10), data, &err) != FM_OK) {
            fprintf(stderr, "%s\n", err.message);
            return 1;
        }
        printf("%s\n", data);
        return 0;
    }
    if (strcmp(argv[1], "nqt") == 0) {
        int64_t nqt = 0;
        if (fm_signaai_nqt_from_signa(argv[2], &nqt, &err) != FM_OK) {
            fprintf(stderr, "%s\n", err.message);
            return 1;
        }
        printf("%lld\n", (long long)nqt);
        return 0;
    }
    if (strcmp(argv[1], "atcode") == 0) {
        printf("%s\n", fm_signaai_at_code_hex());
        return 0;
    }
    usage();
    return 1;
}
