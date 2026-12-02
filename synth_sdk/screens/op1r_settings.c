/* Integer settings in op1.db, table op1rsettings (key TEXT PRIMARY KEY, val INTEGER): the one copy of the DB code the
 * pages share (settings, usb out, FX2 routing, scale). Firmware: GUI / KeyHandler threads only (sqlite). Host: an
 * in-memory table, so the host tests read back what a page saved. Keys are constants of our code (no quoting). */
#include "../op1_synth.h"
#include "op1r_settings.h"

#ifdef OP1_HOST
static struct { const char *k; int v; } tab[32];
static int ntab;
static int find(const char *k)
{
    for (int i = 0; i < ntab; i++) { const char *a = tab[i].k, *b = k; while (*a && *a == *b) a++, b++; if (!*a && !*b) return i; }
    return -1;
}
static int db_get(const char *key, int dflt) { int i = find(key); return i < 0 ? dflt : tab[i].v; }
static void db_put(const char *key, int val)
{
    int i = find(key);
    if (i < 0) { if (ntab == 32) return; i = ntab++; tab[i].k = key; }
    tab[i].v = val;
}
static struct { const char *k; char v[192]; } stab[48];
static int nstab;
static int db_get_str(const char *key, char *out, int size)
{
    for (int i = 0; i < nstab; i++) {
        const char *a = stab[i].k, *b = key; while (*a && *a == *b) a++, b++;
        if (*a || *b) continue;
        int n = 0; for (; stab[i].v[n] && n < size - 1; n++) out[n] = stab[i].v[n];
        out[n] = 0; return n;
    }
    if (size > 0) out[0] = 0;
    return 0;
}
static void db_put_str(const char *key, const char *val)
{
    int i = 0;
    for (; i < nstab; i++) { const char *a = stab[i].k, *b = key; while (*a && *a == *b) a++, b++; if (!*a && !*b) break; }
    if (i == nstab) { if (nstab == 48) return; stab[nstab++].k = key; }
    int n = 0; for (; val[n] && n < 191; n++) stab[i].v[n] = val[n];
    stab[i].v[n] = 0;
}
void op1r_setting_host_clear(void) { ntab = 0; nstab = 0; }
#else
#define DB_HANDLE ((void *(*)(void))0x0196DD44)
#define DB_GET    ((void (*)(void *, void *, const char *))0x0196FBD0)
typedef struct { uint32_t alloc; union { char buf[16]; char *ptr; } u; uint32_t size, cap; uint32_t pad; } dstr;
static const char CREATE[] = "CREATE TABLE IF NOT EXISTS op1rsettings (key TEXT PRIMARY KEY, val INTEGER NOT NULL)";

static char *put_s(char *e, const char *s) { while (*s) *e++ = *s++; return e; }
static char *put_i(char *e, int v)
{
    char d[12]; int n = 0; unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0) *e++ = '-';
    do { d[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n) *e++ = d[--n];
    return e;
}

/* The table, made once without db2::exec: that asserts on any error, and a CREATE needs free pages, so a full
 * flash on the first op1r boot asserted before the UI on every boot. Without it: defaults, nothing saved (db2's get
 * asserts on a missing table too). */
static volatile uint8_t made;
static int table(void *db)
{
    if (!made && !op1_db_write(db, CREATE)) made = 1;
    return made;
}

static int db_get(const char *key, int dflt)
{
    char q[96];                                             /* per call: GUI and KeyHandler both read */
    *put_s(put_s(put_s(q, "SELECT val FROM op1rsettings WHERE key='"), key), "'") = 0;
    void *db = DB_HANDLE();
    if (!table(db)) return dflt;
    dstr s = { 0 };
    DB_GET(&s, db, q);
    const char *p = s.cap > 15 ? s.u.ptr : s.u.buf;         /* (heap copy for long strings, not freed: short values) */
    int n = (int)s.size, i = 0, neg = 0, v = 0;
    if (i < n && p[i] == '-') neg = 1, i++;
    if (i >= n || p[i] < '0' || p[i] > '9') return dflt;
    for (; i < n && p[i] >= '0' && p[i] <= '9'; i++) v = v * 10 + p[i] - '0';
    return neg ? -v : v;
}

static void db_put(const char *key, int val)
{
    char q[112];
    char *e = put_s(q, "INSERT OR REPLACE INTO op1rsettings VALUES ('");
    e = put_i(put_s(put_s(e, key), "',"), val);
    *put_s(e, ")") = 0;
    void *db = DB_HANDLE();
    if (table(db)) op1_db_write(db, q);                     /* (full flash: not saved, no assert) */
}
static int db_get_str(const char *key, char *out, int size)    /* the value as text (a number reads as its digits) */
{
    char q[128];
    *put_s(put_s(put_s(q, "SELECT val FROM op1rsettings WHERE key='"), key), "'") = 0;
    void *db = DB_HANDLE();
    if (size > 0) out[0] = 0;
    if (!table(db)) return 0;
    dstr s = { 0 };
    DB_GET(&s, db, q);
    const char *p = s.cap > 15 ? s.u.ptr : s.u.buf;
    int n = 0;
    for (; n < (int)s.size && n < size - 1; n++) out[n] = p[n];
    if (size > 0) out[n] = 0;
    return n;
}
static void db_put_str(const char *key, const char *val)
{
    char q[256];
    char *e = put_s(put_s(put_s(q, "INSERT OR REPLACE INTO op1rsettings VALUES ('"), key), "','");
    for (int n = 0; val[n]; n++) if (e - q > 240) return; else *e++ = val[n];
    *put_s(e, "')") = 0;
    void *db = DB_HANDLE();
    if (table(db)) op1_db_write(db, q);
}
#endif
/* safe mode (safeboot.c): the defaults, and no table is created or written (a full flash asserts on it) */
int op1r_setting_get(const char *key, int dflt) { return op1r_safe_boot ? dflt : db_get(key, dflt); }
void op1r_setting_put(const char *key, int val) { if (!op1r_safe_boot) db_put(key, val); }
static int str_ok(const char *v)                               /* [A-Za-z0-9 ._,:-]: nothing to quote */
{
    for (; *v; v++) if (!((*v >= 'A' && *v <= 'Z') || (*v >= 'a' && *v <= 'z') || (*v >= '0' && *v <= '9') || *v == ' '
                         || *v == '.' || *v == '_' || *v == ',' || *v == ':' || *v == '-')) return 0;
    return 1;
}
int op1r_setting_get_str(const char *key, char *out, int size) { if (op1r_safe_boot) { if (size > 0) out[0] = 0; return 0; } return db_get_str(key, out, size); }
void op1r_setting_put_str(const char *key, const char *val) { if (!op1r_safe_boot && str_ok(val)) db_put_str(key, val); }
