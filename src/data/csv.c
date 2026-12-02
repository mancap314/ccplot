/* SPDX-License-Identifier: MIT */
#include "data/frame.h"
#include "data/datetime.h"

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Tokenizer                                                                 */
/* ------------------------------------------------------------------------ */

typedef struct {
    char **f;          /* field strings (pointing into the buffer) */
    int nf, capf;
    int *rec;          /* index of each record's first field */
    int *line;         /* source line number of each record */
    int nrec, caprec;
} csv_table;

static int push_field(csv_table *t, char *s)
{
    if (t->nf == t->capf) {
        int n = t->capf ? t->capf * 2 : 256;
        char **nf = realloc(t->f, (size_t)n * sizeof *nf);
        if (!nf) return -1;
        t->f = nf;
        t->capf = n;
    }
    t->f[t->nf++] = s;
    return 0;
}

static int push_record(csv_table *t, int first_field, int line)
{
    if (t->nrec == t->caprec) {
        int n = t->caprec ? t->caprec * 2 : 64;
        int *nr = realloc(t->rec, (size_t)n * sizeof *nr);
        if (!nr) return -1;
        t->rec = nr;
        int *nl = realloc(t->line, (size_t)n * sizeof *nl);
        if (!nl) return -1;
        t->line = nl;
        t->caprec = n;
    }
    t->rec[t->nrec] = first_field;
    t->line[t->nrec] = line;
    t->nrec++;
    return 0;
}

static int rec_len(const csv_table *t, int r)
{
    return (r + 1 < t->nrec ? t->rec[r + 1] : t->nf) - t->rec[r];
}

/*
 * Splits `buf` (modified in place: fields are NUL-terminated and quotes
 * removed) into records. Blank lines are skipped. Returns 0, or -1 with
 * `err` filled.
 */
static int tokenize(char *buf, char sep, csv_table *t, char *err, size_t errsz)
{
    char *p = buf;
    int line = 1;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
        p += 3; /* UTF-8 byte order mark */

    while (*p) {
        /* blank line? */
        if (*p == '\n' || (*p == '\r' && p[1] == '\n')) {
            p += *p == '\r' ? 2 : 1;
            line++;
            continue;
        }
        int rec_line = line;
        if (push_record(t, t->nf, rec_line)) goto oom;
        for (;;) { /* fields of one record */
            char *out = p, *start = p;
            if (*p == '"') {
                p++;
                for (;;) {
                    if (*p == '\0') {
                        snprintf(err, errsz, "line %d: unterminated quoted field", rec_line);
                        return -1;
                    }
                    if (*p == '"') {
                        if (p[1] == '"') { *out++ = '"'; p += 2; continue; }
                        p++;
                        break;
                    }
                    if (*p == '\n') line++;
                    *out++ = *p++;
                }
                /* skip anything up to the separator (e.g. spaces) */
                while (*p && *p != sep && *p != '\n' && *p != '\r') p++;
            } else {
                while (*p && *p != sep && *p != '\n' && !(*p == '\r' && p[1] == '\n')) out++, p++;
            }
            /* Terminating the field may overwrite *p (unquoted fields end
             * exactly at the separator), so branch on the saved char. */
            char end = *p;
            *out = '\0';
            if (push_field(t, start)) goto oom;
            if (end == sep) {
                p++;
                continue;
            }
            if (end == '\r') p += p[1] == '\n' ? 2 : 1, line++;
            else if (end == '\n') p++, line++;
            break;
        }
    }
    return 0;
oom:
    snprintf(err, errsz, "out of memory");
    return -1;
}

/* ------------------------------------------------------------------------ */
/* Type inference                                                            */
/* ------------------------------------------------------------------------ */

static int is_space(char c) { return c == ' ' || c == '\t'; }

/* Parses a whole field as a number, independent of the C locale. */
static int parse_number(const char *s, double *out)
{
    while (is_space(*s)) s++;
    if (!*s) return 0;
    char tmp[128];
    size_t n = strlen(s);
    while (n > 0 && is_space(s[n - 1])) n--;
    if (n == 0 || n >= sizeof tmp) return 0;
    memcpy(tmp, s, n);
    tmp[n] = '\0';
    /* R accepts Inf/-Inf; NaN is treated as NA here */
    if (strcmp(tmp, "Inf") == 0 || strcmp(tmp, "+Inf") == 0) { *out = INFINITY; return 1; }
    if (strcmp(tmp, "-Inf") == 0) { *out = -INFINITY; return 1; }
    if (strcmp(tmp, "NaN") == 0) { *out = NAN; return 1; }
    /* plain decimal syntax only: digits, sign, '.', exponent */
    for (size_t i = 0; i < n; i++) {
        char c = tmp[i];
        if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E'))
            return 0;
    }
    const char *dp = localeconv()->decimal_point;
    if (dp && dp[0] && dp[0] != '.')
        for (size_t i = 0; i < n; i++)
            if (tmp[i] == '.') tmp[i] = dp[0];
    char *end;
    double v = strtod(tmp, &end);
    if (end == tmp || *end != '\0') return 0;
    *out = v;
    return 1;
}

static int is_na_token(const char *s, const char *const *na)
{
    if (strcmp(s, "NA") == 0) return 1;
    if (na)
        for (int i = 0; na[i]; i++)
            if (strcmp(s, na[i]) == 0) return 1;
    return 0;
}

/* ------------------------------------------------------------------------ */
/* read_csv                                                                  */
/* ------------------------------------------------------------------------ */

static char *read_file(const char *path, char *err, size_t errsz)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, errsz, "cannot open \"%s\"", path);
        return NULL;
    }
    size_t cap = 1 << 16, n = 0;
    char *buf = malloc(cap);
    while (buf) {
        size_t got = fread(buf + n, 1, cap - n - 1, f);
        n += got;
        if (n < cap - 1) break;
        char *nb = realloc(buf, cap * 2);
        if (!nb) {
            free(buf);
            buf = NULL;
            break;
        }
        buf = nb;
        cap *= 2;
    }
    int rd_err = ferror(f);
    fclose(f);
    if (!buf || rd_err) {
        free(buf);
        snprintf(err, errsz, "cannot read \"%s\"", path);
        return NULL;
    }
    buf[n] = '\0';
    return buf;
}

CyDataFrame *cy_read_csv_(CyCsvArgs a)
{
    char err[300] = "";
    CyDataFrame *df = cy_df_alloc();
    if (cy_obj_failed(&df->obj)) return df;
    char sep = a.sep ? a.sep : ',';
    const char *what = a.path ? a.path : "text";

    char *buf = NULL;
    if (a.text) {
        size_t n = strlen(a.text) + 1;
        buf = malloc(n);
        if (buf) memcpy(buf, a.text, n);
        else snprintf(err, sizeof err, "out of memory");
    } else if (a.path) {
        buf = read_file(a.path, err, sizeof err);
    } else {
        snprintf(err, sizeof err, "neither .path nor .text given");
    }
    if (!buf) {
        cy_obj_fail(&df->obj, "read_csv(): %s", err);
        return df;
    }

    csv_table t = { 0 };
    double *num = NULL;
    const char **col = NULL;
    if (tokenize(buf, sep, &t, err, sizeof err)) {
        cy_obj_fail(&df->obj, "read_csv(%s): %s", what, err);
        goto done;
    }
    if (t.nrec == 0) goto done; /* empty input: empty data frame */

    int first = a.no_header ? 0 : 1;
    int ndata = t.nrec - first;
    int nfields = ndata > 0 ? rec_len(&t, first) : rec_len(&t, 0);
    int has_rownames = !a.no_header && ndata > 0 && rec_len(&t, 0) == nfields - 1;
    if (!a.no_header && ndata > 0 && !has_rownames && rec_len(&t, 0) != nfields) {
        cy_obj_fail(&df->obj, "read_csv(%s): header has %d fields but line %d has %d", what,
                    rec_len(&t, 0), t.line[first], nfields);
        goto done;
    }
    for (int r = first; r < t.nrec; r++) {
        if (rec_len(&t, r) != nfields) {
            cy_obj_fail(&df->obj, "read_csv(%s): line %d has %d fields, expected %d", what,
                        t.line[r], rec_len(&t, r), nfields);
            goto done;
        }
    }

    num = malloc((size_t)(ndata > 0 ? ndata : 1) * sizeof *num);
    col = malloc((size_t)(ndata > 0 ? ndata : 1) * sizeof *col);
    if (!num || !col) {
        cy_obj_fail(&df->obj, "read_csv(): out of memory");
        goto done;
    }

    int c0 = has_rownames ? 1 : 0;
    for (int j = c0; j < nfields; j++) {
        char name[32];
        const char *cname;
        if (a.no_header) {
            snprintf(name, sizeof name, "V%d", j + 1);
            cname = name;
        } else {
            cname = t.f[t.rec[0] + j - c0];
        }
        /* numeric if every non-NA, non-empty field parses */
        int numeric = 1;
        for (int i = 0; i < ndata && numeric; i++) {
            const char *s = t.f[t.rec[first + i] + j];
            if (is_na_token(s, a.na) || *s == '\0') {
                num[i] = NAN;
                continue;
            }
            numeric = parse_number(s, &num[i]);
        }
        /* otherwise ISO dates or date-times (as readr guesses them) */
        int kind = numeric ? CY_COL_NUM : 0;
        for (int pass = 0; !kind && pass < 2; pass++) {
            int ok = 1, any = 0;
            for (int i = 0; i < ndata && ok; i++) {
                const char *s = t.f[t.rec[first + i] + j];
                num[i] = NAN;
                if (is_na_token(s, a.na) || *s == '\0') continue;
                any = 1;
                ok = pass == 0 ? cy_parse_date(s, &num[i]) : cy_parse_datetime(s, &num[i]);
                if (!ok && pass == 1 && cy_parse_date(s, &num[i])) num[i] *= 86400, ok = 1;
            }
            if (ok && any) kind = pass == 0 ? CY_COL_DATE : CY_COL_DATETIME;
        }
        if (kind == CY_COL_NUM) {
            cy_df_add_num(df, cname, num, ndata);
        } else if (kind) {
            cy_df_add_time(df, cname, num, ndata, (CyColType)kind);
        } else {
            for (int i = 0; i < ndata; i++) {
                const char *s = t.f[t.rec[first + i] + j];
                col[i] = is_na_token(s, a.na) ? NULL : s;
            }
            if (a.strings_as_factors) cy_df_add_factor(df, cname, col, ndata, NULL, 0);
            else cy_df_add_str(df, cname, col, ndata);
        }
        if (cy_obj_failed(&df->obj)) goto done;
    }
    if (has_rownames) {
        for (int i = 0; i < ndata; i++) col[i] = t.f[t.rec[first + i]];
        cy_df_set_rownames(df, col, ndata);
    }

done:
    free(num);
    free(col);
    free(t.f);
    free(t.rec);
    free(t.line);
    free(buf);
    return df;
}
