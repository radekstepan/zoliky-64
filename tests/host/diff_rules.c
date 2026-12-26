/*
 * Differential test: validateMeld() + organizeMeld() in the C port vs the
 * original zoliky-95 TypeScript rules engine.
 *
 * Fixture format (one case every 4 lines):
 *   CASE <n>
 *   IN <id>:<rep|-> ...                 n cards (rep = represented code 0..51)
 *   VAL <valid 0/1> <points> <set|run|-> <pure 0/1>
 *   OUT <n> <id>:<rep|-> ...            organized cards
 *
 * Usage: diff_rules tests/host/data/rules_cases.txt
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/game/engine.h"

uint8_t rng_next(void) { return 0; }
void rng_seed(uint16_t seed) { (void)seed; }

static int parse_rep(const char *s)
{
    if (s[0] == '-') return NO_REP;
    return atoi(s);
}

/* Parse "<tag> [count] id:rep ..." (IN lines have no count, OUT lines do). */
static int parse_cards(char *line, Card *out, int n, bool has_count)
{
    char *tok = strtok(line, " \t\r\n");
    if (!tok) return -1;
    tok = strtok(NULL, " \t\r\n");
    if (!tok) return -1;
    if (has_count) {
        n = atoi(tok);
        if (n < 0 || n > 16) return -1;
        tok = strtok(NULL, " \t\r\n");
    }
    for (int i = 0; i < n; i++) {
        if (!tok) return -1;
        char *colon = strchr(tok, ':');
        if (!colon) return -1;
        *colon = 0;
        out[i].id = (uint8_t)atoi(tok);
        out[i].rep = (uint8_t)parse_rep(colon + 1);
        tok = strtok(NULL, " \t\r\n");
    }
    return n;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/host/data/rules_cases.txt";
    FILE *f = fopen(path, "r");
    char line[8192];
    int cases = 0, val_fail = 0, org_fail = 0;

    if (!f) { perror("open"); return 2; }

    while (fgets(line, sizeof(line), f)) {
        int n;
        Card in[16], expected[16], work[16];
        int ev = 0, epts = 0, epure = 0, on = 0;
        char etype[8] = "-";

        if (sscanf(line, "CASE %d", &n) != 1) continue;
        cases++;

        if (!fgets(line, sizeof(line), f)) break;
        {
            char buf[8192];
            strncpy(buf, line, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
            if (parse_cards(buf, in, n, false) != n) { printf("bad IN line in case %d\n", cases); return 3; }
        }
        if (!fgets(line, sizeof(line), f)) break;
        if (sscanf(line, "VAL %d %d %7s %d", &ev, &epts, etype, &epure) != 4) {
            printf("bad VAL line in case %d\n", cases);
            return 3;
        }
        if (!fgets(line, sizeof(line), f)) break;
        {
            char buf[8192];
            strncpy(buf, line, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
            on = parse_cards(buf, expected, 0, true);
            if (on < 0) { printf("bad OUT line in case %d\n", cases); return 3; }
        }

        memcpy(work, in, sizeof(Card) * (size_t)n);
        MeldInfo v = rules_validate(work, (uint8_t)n);
        int vt = v.type == MELD_SET ? 1 : (v.type == MELD_RUN ? 2 : 0);
        int et = strcmp(etype, "set") == 0 ? 1 : (strcmp(etype, "run") == 0 ? 2 : 0);
        if ((v.valid ? 1 : 0) != ev || (int)v.points != epts || vt != et || (v.pure ? 1 : 0) != epure) {
            val_fail++;
            if (val_fail <= 10) {
                printf("VAL MISMATCH case %d n=%d: C(valid=%d pts=%d type=%d pure=%d) TS(valid=%d pts=%d type=%d pure=%d)\n",
                       cases, n, v.valid ? 1 : 0, v.points, vt, v.pure ? 1 : 0, ev, epts, et, epure);
            }
        }

        memcpy(work, in, sizeof(Card) * (size_t)n);
        rules_organize(work, (uint8_t)n);
        {
            int bad = (on != n);
            for (int i = 0; i < n && i < on && !bad; i++) {
                if (work[i].id != expected[i].id || work[i].rep != expected[i].rep) bad = 1;
            }
            if (bad) {
                org_fail++;
                if (org_fail <= 10) {
                    printf("ORG MISMATCH case %d n=%d\n  C :", cases, n);
                    for (int i = 0; i < n; i++) printf(" %u:%u", work[i].id, work[i].rep);
                    printf("\n  TS:");
                    for (int i = 0; i < on; i++) printf(" %u:%u", expected[i].id, expected[i].rep);
                    printf("\n");
                }
            }
        }
    }
    fclose(f);

    printf("cases=%d val_mismatch=%d org_mismatch=%d\n", cases, val_fail, org_fail);
    return (val_fail || org_fail) ? 1 : 0;
}
