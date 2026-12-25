/*
 * splines.c - the tables of the .DTR files and the .SPL splines.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/mesh.h"
#include "common/splines.h"

/* point and direction of travel on a piece */
void opp_curve(const float A[2], const float B[2], const float C[2], float u,
                      float pos[2], float der[2])
{
    float w0 = (1.0f - u) * (1.0f - u) * 0.5f, w2 = u * u * 0.5f, w1 = 1.0f - w0 - w2;
    for (int k = 0; k < 2; k++) {
        pos[k] = A[k] * w0 + B[k] * w1 + C[k] * w2;
        der[k] = (1.0f - u) * (B[k] - A[k]) + u * (C[k] - B[k]);
    }
}

/* ------------------------------------------- props and moving scenery */

/* a list of MAPnDAT.DTR as rows of words, type prefixes still on */
int dtr_rows(const char *file, const char *section, char rows[][8][24], int max)
{
    FILE *f = fopen(file, "r");
    if (!f) return 0;
    char line[256];
    int in = 0, n = 0;
    while (fgets(line, sizeof line, f) && n < max) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, section, strlen(section))) in = 1; continue; }
        if (!strncmp(p, "END_LIST", 8)) break;
        if (*p == '*' || *p == '\r' || *p == '\n' || !*p) continue;
        int k = 0;
        memset(rows[n], 0, sizeof rows[n]);
        for (char *tok = strtok(p, " \t\r\n"); tok && k < 8; tok = strtok(NULL, " \t\r\n"))
            snprintf(rows[n][k++], 24, "%s", tok);
        if (k) n++;
    }
    fclose(f);
    return n;
}

int splines_load(const char *file, gspline *out, int max)
{
    FILE *f = fopen(file, "rb");
    int n = 0;
    if (!f) return 0;
    int32_t hdr[2];
    while (n < max && fread(hdr, 4, 2, f) == 2) {
        gspline *sp = &out[n];
        if (hdr[0] < 1 || hdr[0] > SPL_NODES_MAX) break;
        if (fread(sp->node, 56, (size_t)hdr[0], f) != (size_t)hdr[0]) break;
        sp->n = hdr[0];
        sp->start = (hdr[1] >= 0 && hdr[1] < hdr[0]) ? hdr[1] : 0;
        n++;
    }
    fclose(f);
    return n;
}

int mesh_by_name(mesh *m, const char *gfxdir, const char *name)
{
    char file[600], up[24];
    int i = 0;
    for (; name[i] && i < 23; i++) up[i] = (char)toupper((unsigned char)name[i]);
    up[i] = 0;
    snprintf(file, sizeof file, "%s/%s.3DX", gfxdir, up);
    return mesh_load_versioned(m, file) == 0;
}
