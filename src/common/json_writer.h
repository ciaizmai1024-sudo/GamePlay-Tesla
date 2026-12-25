#ifndef GAMEPLAY_JSON_WRITER_H
#define GAMEPLAY_JSON_WRITER_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    FILE *fp;
    int depth;
    bool need_comma[32];
} JsonWriter;

static inline void jw_init(JsonWriter *jw, FILE *fp) {
    memset(jw, 0, sizeof(*jw));
    jw->fp = fp;
}

static inline void jw_indent(JsonWriter *jw) {
    for (int i = 0; i < jw->depth; i++) fputs("  ", jw->fp);
}

static inline void jw_comma(JsonWriter *jw) {
    if (jw->need_comma[jw->depth]) fputs(",\n", jw->fp);
    else if (jw->depth > 0) fputc('\n', jw->fp);
    jw->need_comma[jw->depth] = true;
}

static inline void jw_write_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    if (!s) s = "";
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
            case '"':  fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp);  break;
            case '\f': fputs("\\f", fp);  break;
            case '\n': fputs("\\n", fp);  break;
            case '\r': fputs("\\r", fp);  break;
            case '\t': fputs("\\t", fp);  break;
            default:
                if (*p < 0x20) fprintf(fp, "\\u%04x", *p);
                else fputc(*p, fp);
                break;
        }
    }
    fputc('"', fp);
}

static inline void jw_key(JsonWriter *jw, const char *key) {
    jw_comma(jw);
    jw_indent(jw);
    jw_write_escaped(jw->fp, key);
    fputs(": ", jw->fp);
}

static inline void jw_obj_begin(JsonWriter *jw) {
    fputc('{', jw->fp);
    jw->depth++;
    jw->need_comma[jw->depth] = false;
}

static inline void jw_obj_begin_key(JsonWriter *jw, const char *key) {
    jw_key(jw, key);
    jw_obj_begin(jw);
}

static inline void jw_obj_end(JsonWriter *jw) {
    bool had_items = jw->need_comma[jw->depth];
    jw->depth--;
    if (had_items) {
        fputc('\n', jw->fp);
        jw_indent(jw);
    }
    fputc('}', jw->fp);
}

static inline void jw_arr_begin_key(JsonWriter *jw, const char *key) {
    jw_key(jw, key);
    fputc('[', jw->fp);
    jw->depth++;
    jw->need_comma[jw->depth] = false;
}

static inline void jw_arr_obj_begin(JsonWriter *jw) {
    jw_comma(jw);
    jw_indent(jw);
    jw_obj_begin(jw);
}

static inline void jw_arr_str(JsonWriter *jw, const char *val) {
    jw_comma(jw);
    jw_indent(jw);
    jw_write_escaped(jw->fp, val);
}

static inline void jw_arr_end(JsonWriter *jw) {
    bool had_items = jw->need_comma[jw->depth];
    jw->depth--;
    if (had_items) {
        fputc('\n', jw->fp);
        jw_indent(jw);
    }
    fputc(']', jw->fp);
}

static inline void jw_str(JsonWriter *jw, const char *key, const char *val) {
    jw_key(jw, key);
    if (val) jw_write_escaped(jw->fp, val);
    else fputs("null", jw->fp);
}

static inline void jw_bool(JsonWriter *jw, const char *key, bool val) {
    jw_key(jw, key);
    fputs(val ? "true" : "false", jw->fp);
}

static inline void jw_i64(JsonWriter *jw, const char *key, int64_t val) {
    jw_key(jw, key);
    fprintf(jw->fp, "%lld", (long long)val);
}

static inline void jw_u64(JsonWriter *jw, const char *key, uint64_t val) {
    jw_key(jw, key);
    fprintf(jw->fp, "%llu", (unsigned long long)val);
}

static inline void jw_f64(JsonWriter *jw, const char *key, double val) {
    jw_key(jw, key);
    if (isfinite(val)) fprintf(jw->fp, "%.3f", val);
    else fputs("null", jw->fp);
}

static inline void jw_null(JsonWriter *jw, const char *key) {
    jw_key(jw, key);
    fputs("null", jw->fp);
}

#endif
