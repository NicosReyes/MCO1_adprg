/*
********************
Last names: Reyes, Ching
Group #: 2
Language: C
Paradigm(s): Procedural
********************
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>

#define DEFAULT_CSV "bank_transactions.csv"
#define CSV_HEADER "account_name,account_number,date,time,currency,amount,type,current_balance"
#define ANNUAL_RATE 0.05
#define MIN_INITIAL 5000.00
#define MAX_FIELDS 16
#define FIELD_LEN 128
#define CELL_LEN 64
#define LINE_LEN 4096

typedef char string50[51];

typedef struct {
    string50 name;
    long long number;
    double balance;
} Account;

typedef struct {
    Account *list;
    int count;
    int cap;
} Bank;

typedef struct {
    int rowNo;
    string50 name;
    long long number;
    int year, month, day, hour, min, sec;
    long serial;          /* days since 1970-01-01 */
    long long stamp;      /* serial * 86400 + seconds in day */
    int isDeposit;
    double amount;
    double balance;
    int noBalance;
    int accIdx;
} Transaction;

typedef struct {
    Transaction *tx;
    int count;
    int total, php, nonPhp, errors, imputed;
    int loaded;
} Dataset;

/* ===================================================================
   Small helpers
   =================================================================== */
static int isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

static int daysInMonth(int y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (m == 2 && isLeap(y)) ? 29 : d[m - 1];
}

static long daysFromCivil(int y, int m, int d) {
    long era;
    unsigned yoe, doy, doe;
    y -= (m <= 2);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (unsigned)(y - era * 400);
    doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static void trim(char *s) {
    char *p = s;
    size_t n;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

/* "1,234,567.89" style formatting (2 decimals) */
static void formatMoney(double x, char *out) {
    char tmp[64], *p, *dot;
    int neg = 0, intLen, i, o = 0;
    snprintf(tmp, sizeof tmp, "%.2f", x);
    p = tmp;
    if (*p == '-') { neg = 1; p++; }
    dot = strchr(p, '.');
    intLen = (int)(dot - p);
    if (neg) out[o++] = '-';
    for (i = 0; i < intLen; i++) {
        if (i > 0 && (intLen - i) % 3 == 0) out[o++] = ',';
        out[o++] = p[i];
    }
    strcpy(out + o, dot);
}

static void formatCount(int n, char *out) {
    char tmp[32];
    int len, i, o = 0;
    snprintf(tmp, sizeof tmp, "%d", n);
    len = (int)strlen(tmp);
    for (i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) out[o++] = ',';
        out[o++] = tmp[i];
    }
    out[o] = '\0';
}

static double roundCents(double x) { return floor(x * 100.0 + 0.5) / 100.0; }

/* Splits one CSV line (handles "quoted,fields"). Returns number of fields. */
static int splitCsv(const char *line, char fields[][FIELD_LEN]) {
    int nf = 0, len = 0, inQ = 0;
    const char *p;
    for (p = line; ; p++) {
        char c = *p;
        if (inQ) {
            if (c == '"') {
                if (p[1] == '"') { if (len < FIELD_LEN - 1) fields[nf][len++] = '"'; p++; }
                else inQ = 0;
            } else if (c != '\0') {
                if (len < FIELD_LEN - 1) fields[nf][len++] = c;
            }
        } else if (c == '"') {
            inQ = 1;
        } else if (c == ',' || c == '\0' || c == '\r' || c == '\n') {
            fields[nf][len] = '\0';
            trim(fields[nf]);
            nf++;
            len = 0;
            if (c != ',' || nf >= MAX_FIELDS) break;
        } else {
            if (len < FIELD_LEN - 1) fields[nf][len++] = c;
        }
        if (c == '\0') break;
    }
    return nf;
}

static void writeCsvField(FILE *f, const char *s) {
    if (strchr(s, ',') || strchr(s, '"')) {
        const char *p;
        fputc('"', f);
        for (p = s; *p; p++) { if (*p == '"') fputc('"', f); fputc(*p, f); }
        fputc('"', f);
    } else fputs(s, f);
}

/* Writes one CSV row to f; rowIdx < 0 means header; first 2 data rows are previewed. */
static void emitRow(FILE *f, int n, char cells[][CELL_LEN], int rowIdx, int isHeader) {
    int i;
    for (i = 0; i < n; i++) { if (i) fputc(',', f); writeCsvField(f, cells[i]); }
    fputc('\n', f);
    if (isHeader || rowIdx < 2) {
        for (i = 0; i < n; i++) printf("%s%s", i ? " | " : "", cells[i]);
        printf("\n");
    }
}

/* ===================================================================
   Console input helpers
   =================================================================== */
static void readInput(const char *msg, char *buf, size_t size) {
    printf("%s", msg);
    fflush(stdout);
    if (!fgets(buf, (int)size, stdin)) { printf("\n"); exit(0); }  /* EOF -> quit cleanly */
    buf[strcspn(buf, "\r\n")] = '\0';
    trim(buf);
}

static int promptInt(const char *msg, int *out) {
    char b[64], *end;
    long v;
    readInput(msg, b, sizeof b);
    v = strtol(b, &end, 10);
    if (end == b || *end != '\0') return 0;
    *out = (int)v;
    return 1;
}

static int parseAmount(const char *s, double *out) {
    char b[FIELD_LEN], *end;
    int i, j = 0;
    double v;
    for (i = 0; s[i] && j < FIELD_LEN - 1; i++) if (s[i] != ',') b[j++] = s[i];
    b[j] = '\0';
    if (j == 0) return 0;
    v = strtod(b, &end);
    if (end == b || *end != '\0' || !isfinite(v)) return 0;
    *out = v;
    return 1;
}

static int promptAmount(const char *msg, double *out) {
    char b[FIELD_LEN];
    readInput(msg, b, sizeof b);
    return parseAmount(b, out);
}

static int askYesNo(const char *msg) {
    char b[16];
    while (1) {
        readInput(msg, b, sizeof b);
        if (strcmp(b, "Y") == 0 || strcmp(b, "y") == 0) return 1;
        if (strcmp(b, "N") == 0 || strcmp(b, "n") == 0) return 0;
        printf("Please enter Y or N.\n");
    }
}

/* ===================================================================
   Data ingestion (REQ-0003 .. REQ-0005)
   =================================================================== */
static int parseDate(const char *s, int *y, int *m, int *d) {
    int n = 0;
    if (sscanf(s, "%d/%d/%d%n", d, m, y, &n) != 3 || s[n] != '\0') return 0;
    if (*y < 1900 || *y > 2200 || *m < 1 || *m > 12 || *d < 1 || *d > daysInMonth(*y, *m)) return 0;
    return 1;
}

static int parseTime(const char *s, int *h, int *mi, int *se) {
    int n = 0;
    if (sscanf(s, "%d:%d:%d%n", h, mi, se, &n) != 3 || s[n] != '\0') return 0;
    return *h >= 0 && *h < 24 && *mi >= 0 && *mi < 60 && *se >= 0 && *se < 60;
}

static void logMsg(FILE **log, const char *logPath, int lineNo, const char *fmt, ...);

static int cmpTx(const void *a, const void *b) {
    const Transaction *x = (const Transaction *)a, *y = (const Transaction *)b;
    if (x->stamp != y->stamp) return x->stamp < y->stamp ? -1 : 1;
    return x->rowNo - y->rowNo;
}

#include <stdarg.h>
static void logMsg(FILE **log, const char *logPath, int lineNo, const char *fmt, ...) {
    va_list ap;
    if (!logPath) return;
    if (!*log) *log = fopen(logPath, "w");
    if (!*log) return;
    fprintf(*log, "Line %d: ", lineNo);
    va_start(ap, fmt);
    vfprintf(*log, fmt, ap);
    va_end(ap);
    fputc('\n', *log);
}

static int colIndex(char names[][FIELD_LEN], int n, const char *want) {
    int i;
    for (i = 0; i < n; i++) if (strcmp(names[i], want) == 0) return i;
    return -1;
}

/*
 * Reads the CSV, validates and cleans every row.
 *  - counts total rows and logs each unparseable / incomplete row
 *  - keeps PHP rows only (other currencies are excluded, not errors)
 *  - converts money to double and dates/times to numbers
 *  - a missing current_balance is imputed (previous balance +/- amount);
 *    any other incomplete row is filtered out
 * logPath may be NULL (quiet load). Returns 1 on success, 0 on failure (err set).
 */
static int loadDataset(const char *path, const char *logPath, Dataset *ds, char *err) {
    FILE *f = fopen(path, "r"), *log = NULL;
    char line[LINE_LEN], fields[MAX_FIELDS][FIELD_LEN];
    int lineNo = 0, cap = 1024, i, nf;
    int iName, iNum, iDate, iTime, iCur, iAmt, iType, iBal;
    Transaction *tx;

    memset(ds, 0, sizeof *ds);
    if (!f) { snprintf(err, 200, "File not found: %s", path); return 0; }
    if (!fgets(line, sizeof line, f)) { fclose(f); snprintf(err, 200, "File is empty: %s", path); return 0; }
    lineNo = 1;
    {
        char *h = line;
        if ((unsigned char)h[0] == 0xEF && (unsigned char)h[1] == 0xBB && (unsigned char)h[2] == 0xBF) h += 3;
        nf = splitCsv(h, fields);
    }
    for (i = 0; i < nf; i++) for (char *p = fields[i]; *p; p++) *p = (char)tolower((unsigned char)*p);
    iName = colIndex(fields, nf, "account_name");
    iNum = colIndex(fields, nf, "account_number");
    iDate = colIndex(fields, nf, "date");
    iTime = colIndex(fields, nf, "time");
    iCur = colIndex(fields, nf, "currency");
    iAmt = colIndex(fields, nf, "amount");
    iType = colIndex(fields, nf, "type");
    iBal = colIndex(fields, nf, "current_balance");
    if (iName < 0 || iNum < 0 || iDate < 0 || iTime < 0 || iCur < 0 || iAmt < 0 || iType < 0) {
        fclose(f);
        snprintf(err, 200, "Missing required column(s) in header");
        return 0;
    }

    tx = (Transaction *)malloc(sizeof(Transaction) * (size_t)cap);
    while (fgets(line, sizeof line, f)) {
        char cell[7][FIELD_LEN];
        char balText[FIELD_LEN];
        int y, m, d, hh, mi, ss, isDep, k, len;
        double amount, bal;
        long long number;
        const int idx[7] = {iName, iNum, iDate, iTime, iCur, iAmt, iType};
        const char *colName[7] = {"account_name", "account_number", "date", "time", "currency", "amount", "type"};
        Transaction *t;

        lineNo++;
        for (k = 0, len = 0; line[k]; k++) if (!isspace((unsigned char)line[k])) { len = 1; break; }
        if (!len) continue;                       /* blank line */
        ds->total++;
        nf = splitCsv(line, fields);
        for (k = 0; k < 7; k++) {
            if (idx[k] < nf) strcpy(cell[k], fields[idx[k]]); else cell[k][0] = '\0';
        }
        if (iBal >= 0 && iBal < nf) strcpy(balText, fields[iBal]); else balText[0] = '\0';

        for (k = 0; k < 7; k++) if (cell[k][0] == '\0') break;
        if (k < 7) { ds->errors++; logMsg(&log, logPath, lineNo, "missing %s", colName[k]); continue; }
        if (!parseDate(cell[2], &y, &m, &d)) { ds->errors++; logMsg(&log, logPath, lineNo, "invalid date '%s'", cell[2]); continue; }
        if (!parseTime(cell[3], &hh, &mi, &ss)) { ds->errors++; logMsg(&log, logPath, lineNo, "invalid time '%s'", cell[3]); continue; }
        if (!parseAmount(cell[5], &amount) || amount <= 0.0) { ds->errors++; logMsg(&log, logPath, lineNo, "invalid amount '%s'", cell[5]); continue; }
        for (char *p = cell[6]; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (strcmp(cell[6], "deposit") == 0) isDep = 1;
        else if (strcmp(cell[6], "withdrawal") == 0) isDep = 0;
        else { ds->errors++; logMsg(&log, logPath, lineNo, "invalid type '%s'", cell[6]); continue; }
        {
            int ok = (strlen(cell[1]) == 10);
            for (k = 0; ok && cell[1][k]; k++) if (!isdigit((unsigned char)cell[1][k])) ok = 0;
            if (!ok) { ds->errors++; logMsg(&log, logPath, lineNo, "invalid account number '%s'", cell[1]); continue; }
            number = atoll(cell[1]);
        }

        for (char *p = cell[4]; *p; p++) *p = (char)toupper((unsigned char)*p);
        if (strcmp(cell[4], "PHP") != 0) { ds->nonPhp++; continue; }   /* currency filter */
        ds->php++;

        if (ds->count == cap) { cap *= 2; tx = (Transaction *)realloc(tx, sizeof(Transaction) * (size_t)cap); }
        t = &tx[ds->count++];
        t->rowNo = lineNo;
        strncpy(t->name, cell[0], 50); t->name[50] = '\0';
        t->number = number;
        t->year = y; t->month = m; t->day = d; t->hour = hh; t->min = mi; t->sec = ss;
        t->serial = daysFromCivil(y, m, d);
        t->stamp = (long long)t->serial * 86400LL + hh * 3600 + mi * 60 + ss;
        t->isDeposit = isDep;
        t->amount = amount;
        t->noBalance = !parseAmount(balText, &bal);
        t->balance = t->noBalance ? 0.0 : bal;
        t->accIdx = -1;
    }
    fclose(f);

    /* chronological order (file order breaks ties), then impute missing balances */
    qsort(tx, (size_t)ds->count, sizeof(Transaction), cmpTx);
    {
        long long *nums = (long long *)malloc(sizeof(long long) * (size_t)(ds->count + 1));
        double *bals = (double *)malloc(sizeof(double) * (size_t)(ds->count + 1));
        int na = 0, j;
        for (i = 0; i < ds->count; i++) {
            Transaction *t = &tx[i];
            for (j = 0; j < na; j++) if (nums[j] == t->number) break;
            if (j == na) { nums[na] = t->number; bals[na] = 0.0; na++; }
            if (t->noBalance) {
                t->balance = t->isDeposit ? bals[j] + t->amount : bals[j] - t->amount;
                ds->imputed++;
                logMsg(&log, logPath, t->rowNo, "missing current_balance imputed as %.2f", t->balance);
            }
            bals[j] = t->balance;
        }
        free(nums); free(bals);
    }
    if (log) fclose(log);
    ds->tx = tx;
    ds->loaded = 1;
    return 1;
}

/* ===================================================================
   Interest (shared by "Show Interest Amount" and Report 2)
   =================================================================== */
static double projectInterest(double balance, int days) {
    double b = balance;
    int d;
    for (d = 1; d <= days; d++) b += b * (ANNUAL_RATE / 365.0);   /* Daily Interest = EOD Balance x (Rate / 365) */
    return b - balance;
}

/* ===================================================================
   Reports (REQ-0006 .. REQ-0010)
   =================================================================== */
typedef struct {
    Dataset *ds;
    Account *acc;       /* accounts in order of first appearance */
    int na;
    int *order;         /* tx indices grouped by account, chronological inside */
    int *start;         /* start[a] .. start[a+1] */
    long asOfSerial;
    int asY, asM, asD;
    int lmY, lmM, lmDays;
    double totalInterest;
} ReportCtx;

#define TXA(c, a, i) ((c)->ds->tx[(c)->order[(c)->start[(a)] + (i)]])
#define NTX(c, a) ((c)->start[(a) + 1] - (c)->start[(a)])

static void buildContext(ReportCtx *c, Dataset *ds) {
    int i, j;
    int *cnt;
    Transaction *last;
    memset(c, 0, sizeof *c);
    c->ds = ds;
    c->acc = (Account *)malloc(sizeof(Account) * (size_t)ds->count);
    for (i = 0; i < ds->count; i++) {
        Transaction *t = &ds->tx[i];
        for (j = 0; j < c->na; j++) if (c->acc[j].number == t->number) break;
        if (j == c->na) { c->acc[j].number = t->number; c->na++; }
        strcpy(c->acc[j].name, t->name);
        c->acc[j].balance = t->balance;
        t->accIdx = j;
    }
    cnt = (int *)calloc((size_t)c->na + 1, sizeof(int));
    c->start = (int *)calloc((size_t)c->na + 2, sizeof(int));
    c->order = (int *)malloc(sizeof(int) * (size_t)ds->count);
    for (i = 0; i < ds->count; i++) cnt[ds->tx[i].accIdx]++;
    for (j = 0; j < c->na; j++) c->start[j + 1] = c->start[j] + cnt[j];
    memset(cnt, 0, sizeof(int) * (size_t)(c->na + 1));
    for (i = 0; i < ds->count; i++) {
        int a = ds->tx[i].accIdx;
        c->order[c->start[a] + cnt[a]++] = i;
    }
    free(cnt);

    last = &ds->tx[ds->count - 1];           /* latest date in the data (sorted) */
    c->asOfSerial = last->serial;
    c->asY = last->year; c->asM = last->month; c->asD = last->day;
    c->lmY = c->asY; c->lmM = c->asM - 1;
    if (c->lmM == 0) { c->lmM = 12; c->lmY--; }
    c->lmDays = daysInMonth(c->lmY, c->lmM);
}

static void freeContext(ReportCtx *c) { free(c->acc); free(c->order); free(c->start); }

/* ---- Report 1: Banking Privilege Tiers ---- */
typedef struct { int a; const char *name; long age; double bal, adb; } R1;
static int cmpR1(const void *x, const void *y) {
    const R1 *p = (const R1 *)x, *q = (const R1 *)y;
    if (p->adb != q->adb) return p->adb > q->adb ? -1 : 1;
    int s = strcmp(p->name, q->name);
    return s ? s : p->a - q->a;
}

static void report1(ReportCtx *c) {
    R1 *rows = (R1 *)malloc(sizeof(R1) * (size_t)(c->na + 1));
    int n = 0, a, i, day;
    char cells[5][CELL_LEN];
    FILE *f;
    for (a = 0; a < c->na; a++) {
        double sum = 0.0, bal = 0.0, adb;
        i = 0;
        for (day = 1; day <= c->lmDays; day++) {
            long ser = daysFromCivil(c->lmY, c->lmM, day);
            while (i < NTX(c, a) && TXA(c, a, i).serial <= ser) { bal = TXA(c, a, i).balance; i++; }
            sum += bal;
        }
        adb = sum / c->lmDays;
        if (adb >= 100000.00) {
            rows[n].a = a;
            rows[n].name = c->acc[a].name;
            rows[n].age = c->asOfSerial - TXA(c, a, 0).serial;
            rows[n].bal = TXA(c, a, NTX(c, a) - 1).balance;
            rows[n].adb = adb;
            n++;
        }
    }
    qsort(rows, (size_t)n, sizeof(R1), cmpR1);
    f = fopen("report1_banking_privilege_tiers.csv", "w");
    printf("Report 1: Banking Privilege Tiers\n");
    strcpy(cells[0], "AccountName"); strcpy(cells[1], "AccountAge"); strcpy(cells[2], "CurrentBalance");
    strcpy(cells[3], "AverageDailyBalance"); strcpy(cells[4], "PrivilegeTier");
    emitRow(f, 5, cells, -1, 1);
    for (i = 0; i < n; i++) {
        strcpy(cells[0], rows[i].name);
        snprintf(cells[1], CELL_LEN, "%ld", rows[i].age);
        formatMoney(rows[i].bal, cells[2]);
        formatMoney(rows[i].adb, cells[3]);
        strcpy(cells[4], rows[i].adb < 500000.00 ? "Silver" : rows[i].adb < 1000000.00 ? "Gold" : "Platinum");
        emitRow(f, 5, cells, i, 0);
    }
    if (n == 0) printf("(no rows)\n");
    fclose(f);
    printf("(Full table exported to report1_banking_privilege_tiers.csv)\n\n");
    free(rows);
}

/* ---- Report 2: Interest Expense Projection ---- */
typedef struct { int a; const char *name; double bal, interest; } R2;
static int cmpR2(const void *x, const void *y) {
    const R2 *p = (const R2 *)x, *q = (const R2 *)y;
    if (p->interest != q->interest) return p->interest > q->interest ? -1 : 1;
    int s = strcmp(p->name, q->name);
    return s ? s : p->a - q->a;
}

static void report2(ReportCtx *c) {
    R2 *rows = (R2 *)malloc(sizeof(R2) * (size_t)(c->na + 1));
    int n = 0, a, i;
    char cells[3][CELL_LEN];
    FILE *f;
    for (a = 0; a < c->na; a++) {
        double bal = TXA(c, a, NTX(c, a) - 1).balance;
        if (bal >= 10000.00) {
            rows[n].a = a; rows[n].name = c->acc[a].name; rows[n].bal = bal;
            rows[n].interest = projectInterest(bal, 30);
            n++;
        }
    }
    qsort(rows, (size_t)n, sizeof(R2), cmpR2);
    c->totalInterest = 0.0;
    for (i = 0; i < n; i++) c->totalInterest += rows[i].interest;
    f = fopen("report2_interest_expense_projection.csv", "w");
    printf("Report 2: Interest Expense Projection\n");
    strcpy(cells[0], "AccountName"); strcpy(cells[1], "CurrentBalance"); strcpy(cells[2], "ExpectedInterest");
    emitRow(f, 3, cells, -1, 1);
    for (i = 0; i < n; i++) {
        strcpy(cells[0], rows[i].name);
        formatMoney(rows[i].bal, cells[1]);
        formatMoney(rows[i].interest, cells[2]);
        emitRow(f, 3, cells, i, 0);
    }
    if (n == 0) printf("(no rows)\n");
    fclose(f);
    printf("(Full table exported to report2_interest_expense_projection.csv)\n\n");
    free(rows);
}

/* ---- Report 3: Suspicious Client Behavior ---- */
typedef struct {
    int a; const char *name;
    int y, m, d; long serial;
    double withdrawn, deposited;
    int depCount, hasVel, susp;
    double velocity;
} R3;
static int cmpR3(const void *x, const void *y) {
    const R3 *p = (const R3 *)x, *q = (const R3 *)y;
    int s;
    if (p->serial != q->serial) return p->serial < q->serial ? -1 : 1;
    if (p->susp != q->susp) return q->susp - p->susp;       /* Suspicious first */
    s = strcmp(p->name, q->name);
    return s ? s : p->a - q->a;
}

static void report3(ReportCtx *c) {
    R3 *rows = (R3 *)malloc(sizeof(R3) * (size_t)(c->ds->count + 1));
    int n = 0, a, i, j;
    char cells[7][CELL_LEN];
    FILE *f;
    for (a = 0; a < c->na; a++) {
        i = 0;
        while (i < NTX(c, a)) {
            Transaction *first = &TXA(c, a, i);
            R3 *r = &rows[n++];
            memset(r, 0, sizeof *r);
            r->a = a; r->name = c->acc[a].name;
            r->y = first->year; r->m = first->month; r->d = first->day; r->serial = first->serial;
            for (j = i; j < NTX(c, a) && TXA(c, a, j).serial == first->serial; j++) {
                if (TXA(c, a, j).isDeposit) { r->depCount++; r->deposited += TXA(c, a, j).amount; }
                else r->withdrawn += TXA(c, a, j).amount;
            }
            i = j;
            r->hasVel = r->deposited > 0.0;
            r->velocity = r->hasVel ? r->withdrawn / r->deposited * 100.0 : 0.0;
            r->susp = (r->withdrawn >= 500000.00) || (r->hasVel && r->velocity >= 90.0);
        }
    }
    qsort(rows, (size_t)n, sizeof(R3), cmpR3);
    f = fopen("report3_suspicious_client_behavior.csv", "w");
    printf("Report 3: Suspicious Client Behavior\n");
    strcpy(cells[0], "AccountName"); strcpy(cells[1], "Date"); strcpy(cells[2], "TotalWithdrawalAmounts");
    strcpy(cells[3], "NumberOfDeposits"); strcpy(cells[4], "TotalDepositAmounts");
    strcpy(cells[5], "TurnoverVelocity(%)"); strcpy(cells[6], "RiskFlagLevel");
    emitRow(f, 7, cells, -1, 1);
    for (i = 0; i < n; i++) {
        strcpy(cells[0], rows[i].name);
        snprintf(cells[1], CELL_LEN, "%02d/%02d/%04d", rows[i].d, rows[i].m, rows[i].y);
        formatMoney(rows[i].withdrawn, cells[2]);
        snprintf(cells[3], CELL_LEN, "%d", rows[i].depCount);
        formatMoney(rows[i].deposited, cells[4]);
        if (rows[i].hasVel) formatMoney(rows[i].velocity, cells[5]); else strcpy(cells[5], "N/A");
        strcpy(cells[6], rows[i].susp ? "Suspicious" : "Normal");
        emitRow(f, 7, cells, i, 0);
    }
    fclose(f);
    printf("(Full table exported to report3_suspicious_client_behavior.csv)\n\n");
    free(rows);
}

/* ---- Report 4 (custom): Monthly Net Cash Flow Watchlist ----
 * JUSTIFICATION: A bank's liquidity depends on deposits staying in the bank. Reports 1-3
 * look at balances, interest cost and single-day risk, but none shows which clients are
 * steadily draining their accounts. This report summarises LAST MONTH per client
 * (deposits, withdrawals, net cash flow) and sorts by net cash flow ascending, so the
 * clients with the largest net OUTFLOW come first. Relationship managers can contact
 * them early (retention) and treasury can forecast funding needs.
 */
typedef struct { int a; const char *name; int n; double dep, wd, net, bal; } R4;
static int cmpR4(const void *x, const void *y) {
    const R4 *p = (const R4 *)x, *q = (const R4 *)y;
    if (p->net != q->net) return p->net < q->net ? -1 : 1;
    int s = strcmp(p->name, q->name);
    return s ? s : p->a - q->a;
}

static void report4(ReportCtx *c) {
    R4 *rows = (R4 *)malloc(sizeof(R4) * (size_t)(c->na + 1));
    int a, i;
    char cells[7][CELL_LEN];
    FILE *f;
    for (a = 0; a < c->na; a++) {
        R4 *r = &rows[a];
        memset(r, 0, sizeof *r);
        r->a = a; r->name = c->acc[a].name;
        for (i = 0; i < NTX(c, a); i++) {
            Transaction *t = &TXA(c, a, i);
            if (t->year == c->lmY && t->month == c->lmM) {
                r->n++;
                if (t->isDeposit) r->dep += t->amount; else r->wd += t->amount;
            }
        }
        r->net = r->dep - r->wd;
        r->bal = TXA(c, a, NTX(c, a) - 1).balance;
    }
    qsort(rows, (size_t)c->na, sizeof(R4), cmpR4);
    f = fopen("report4_net_cash_flow_watchlist.csv", "w");
    printf("Report 4: Monthly Net Cash Flow Watchlist (custom)\n");
    strcpy(cells[0], "AccountName"); strcpy(cells[1], "TransactionCount"); strcpy(cells[2], "TotalDeposits");
    strcpy(cells[3], "TotalWithdrawals"); strcpy(cells[4], "NetCashFlow"); strcpy(cells[5], "CurrentBalance");
    strcpy(cells[6], "FlowStatus");
    emitRow(f, 7, cells, -1, 1);
    for (i = 0; i < c->na; i++) {
        strcpy(cells[0], rows[i].name);
        snprintf(cells[1], CELL_LEN, "%d", rows[i].n);
        formatMoney(rows[i].dep, cells[2]);
        formatMoney(rows[i].wd, cells[3]);
        formatMoney(rows[i].net, cells[4]);
        formatMoney(rows[i].bal, cells[5]);
        strcpy(cells[6], rows[i].net < 0 ? "Net Outflow" : "Net Inflow");
        emitRow(f, 7, cells, i, 0);
    }
    fclose(f);
    printf("(Full table exported to report4_net_cash_flow_watchlist.csv)\n\n");
    free(rows);
}

/* ---- summary.json ---- */
static void summary(ReportCtx *c) {
    double totalDep = 0.0, totalWd = 0.0, totalBal = 0.0;
    int i;
    FILE *f;
    for (i = 0; i < c->ds->count; i++) {
        if (c->ds->tx[i].isDeposit) totalDep += c->ds->tx[i].amount; else totalWd += c->ds->tx[i].amount;
    }
    for (i = 0; i < c->na; i++) totalBal += c->acc[i].balance;
    f = fopen("summary.json", "w");
    fprintf(f, "{\n  \"total_accounts\": %d,\n  \"total_deposits\": %.2f,\n  \"total_withdrawals\": %.2f,\n"
               "  \"total_balance\": %.2f,\n  \"total_interest_expense\": %.2f\n}\n",
            c->na, totalDep, totalWd, totalBal, c->totalInterest);
    fclose(f);
    printf("Summary State (summary.json):\n");
    printf("{\n  \"total_accounts\": %d,\n  \"total_deposits\": %.2f,\n  \"total_withdrawals\": %.2f,\n"
           "  \"total_balance\": %.2f,\n  \"total_interest_expense\": %.2f\n}\n\n",
           c->na, totalDep, totalWd, totalBal, c->totalInterest);
}

static void generateAll(Dataset *ds) {
    static const char *months[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY",
                                   "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
    ReportCtx c;
    buildContext(&c, ds);
    printf("Using data up to %02d/%02d/%04d; last month = %s %d\n\n",
           c.asD, c.asM, c.asY, months[c.lmM - 1], c.lmY);
    report1(&c);
    report2(&c);
    report3(&c);
    report4(&c);
    summary(&c);
    freeContext(&c);
}

/* ===================================================================
   Account storage (REQ-0001, REQ-0002)
   =================================================================== */
static void bankAdd(Bank *b, const char *name, long long number, double balance) {
    if (b->count == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 128;
        b->list = (Account *)realloc(b->list, sizeof(Account) * (size_t)b->cap);
    }
    strncpy(b->list[b->count].name, name, 50);
    b->list[b->count].name[50] = '\0';
    b->list[b->count].number = number;
    b->list[b->count].balance = balance;
    b->count++;
}

/* Rebuilds accounts (latest balance per account) from the CSV so work persists between runs. */
static void loadBankFromFile(const char *path, Bank *bank) {
    Dataset ds;
    char err[256];
    int i, j;
    bank->count = 0;
    if (!loadDataset(path, NULL, &ds, err)) return;
    for (i = 0; i < ds.count; i++) {
        Transaction *t = &ds.tx[i];
        for (j = 0; j < bank->count; j++) if (bank->list[j].number == t->number) break;
        if (j == bank->count) bankAdd(bank, t->name, t->number, t->balance);
        else bank->list[j].balance = t->balance;
    }
    free(ds.tx);
}

static Account *findAccount(Bank *bank, const char *input) {
    char num[32];
    int i;
    for (i = 0; i < bank->count; i++) {
        snprintf(num, sizeof num, "%lld", bank->list[i].number);
#ifdef _WIN32
        if (_stricmp(bank->list[i].name, input) == 0 || strcmp(num, input) == 0) return &bank->list[i];
#else
        if (strcasecmp(bank->list[i].name, input) == 0 || strcmp(num, input) == 0) return &bank->list[i];
#endif
    }
    return NULL;
}

static Account *askAccount(Bank *bank) {
    char in[FIELD_LEN];
    Account *acc;
    readInput("Account Name (or Account Number): ", in, sizeof in);
    acc = findAccount(bank, in);
    if (!acc) printf("\nError: Account not found.\n\n");
    return acc;
}

/* REQ-0002: append one transaction row to the CSV. */
static void saveTransaction(const char *path, const Account *acc, const char *type, double amount) {
    FILE *f = fopen(path, "rb");
    long size = 0;
    int lastChar = '\n';
    time_t now;
    struct tm *lt;
    if (f) {
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        if (size > 0) { fseek(f, -1, SEEK_END); lastChar = fgetc(f); }
        fclose(f);
    }
    f = fopen(path, "ab");
    if (!f) { printf("Warning: could not write to %s\n", path); return; }
    if (size == 0) fputs(CSV_HEADER "\r\n", f);
    else if (lastChar != '\n') fputs("\r\n", f);
    now = time(NULL);
    lt = localtime(&now);
    writeCsvField(f, acc->name);
    fprintf(f, ",%lld,%02d/%02d/%04d,%02d:%02d:%02d,PHP,%.2f,%s,%.2f\r\n", acc->number,
            lt->tm_mday, lt->tm_mon + 1, lt->tm_year + 1900, lt->tm_hour, lt->tm_min, lt->tm_sec,
            amount, type, acc->balance);
    fclose(f);
}

/* ===================================================================
   Menu functions (from MCO1, extended)
   =================================================================== */
static int mainMenu(void) {
    int choice;
    printf("Select Transaction:\n"
           "[1] Register Account\n"
           "[2] Deposit Amount\n"
           "[3] Withdraw Amount\n"
           "[4] Currency Exchange\n"
           "[5] Record Exchange Rates\n"
           "[6] Show Interest Amount\n"
           "[7] Generate Reports\n"
           "[0] Exit\n");
    if (!promptInt("\nChoice: ", &choice)) choice = -1;
    printf("\n***\nChoice: %d\n\n", choice);
    return choice;
}

static int isValidName(const char *n) {
    int words = 0, inWord = 0;
    const char *p;
    if (!isalpha((unsigned char)n[0])) return 0;
    for (p = n; *p; p++) {
        if (*p == ' ') inWord = 0;
        else if (isalpha((unsigned char)*p) || *p == '.' || *p == '\'' || *p == '-') { if (!inWord) words++; inWord = 1; }
        else return 0;
    }
    return words >= 2;
}

static void registerAcc(Bank *bank, const char *csvPath) {
    do {
        char name[FIELD_LEN], clean[FIELD_LEN], money[64];
        double initial;
        long long next = 1092000000LL;
        int i, j = 0, prevSpace = 0;
        printf("Register Account\n");
        readInput("Account Name (First name Last name): ", name, sizeof name);
        for (i = 0; name[i]; i++) {                       /* collapse repeated spaces */
            if (name[i] == ' ') { if (prevSpace) continue; prevSpace = 1; } else prevSpace = 0;
            clean[j++] = name[i];
        }
        clean[j] = '\0';
        if (!isValidName(clean) || strlen(clean) > 50) {
            printf("\nError: Enter a first name and a last name (letters only, no commas).\n\n");
            continue;
        }
        if (findAccount(bank, clean)) { printf("\nError: An account with that name already exists.\n\n"); continue; }
        if (!promptAmount("Initial Deposit: ", &initial) || initial < MIN_INITIAL) {
            formatMoney(MIN_INITIAL, money);
            printf("\nError: Initial deposit must be at least Php %s.\n\n", money);
            continue;
        }
        for (i = 0; i < bank->count; i++) if (bank->list[i].number > next) next = bank->list[i].number;
        next++;
        bankAdd(bank, clean, next, roundCents(initial));
        saveTransaction(csvPath, &bank->list[bank->count - 1], "deposit", bank->list[bank->count - 1].balance);
        printf("\n***\nAccount Number: %lld\nAccount created successfully!\n\n", next);
    } while (askYesNo("Register another account? (Y/N): "));
    printf("\n");
}

static void depositAmt(Bank *bank, const char *csvPath) {
    do {
        Account *acc;
        double amt, r;
        printf("Deposit Amount\n");
        acc = askAccount(bank);
        if (!acc) continue;
        printf("Account Name: %s\nCurrent Balance: %.2f\nCurrency: PHP\n", acc->name, acc->balance);
        if (!promptAmount("Deposit Amount: ", &amt) || amt <= 0.0) { printf("\nError: Invalid amount.\n\n"); continue; }
        r = roundCents(amt);
        acc->balance = roundCents(acc->balance + r);
        saveTransaction(csvPath, acc, "deposit", r);
        printf("Updated Balance: %.2f\n\n", acc->balance);
    } while (askYesNo("Deposit another amount? (Y/N): "));
    printf("\n");
}

static void withdrawAmt(Bank *bank, const char *csvPath) {
    do {
        Account *acc;
        double amt, r;
        printf("Withdraw Amount\n");
        acc = askAccount(bank);
        if (!acc) continue;
        printf("Account Name: %s\nCurrent Balance: %.2f\nCurrency: PHP\n", acc->name, acc->balance);
        if (!promptAmount("Withdraw Amount: ", &amt) || amt <= 0.0) { printf("\nError: Invalid amount.\n\n"); continue; }
        r = roundCents(amt);
        if (r > acc->balance) { printf("\n***\nError: Insufficient funds!\n\n"); continue; }
        acc->balance = roundCents(acc->balance - r);
        saveTransaction(csvPath, acc, "withdrawal", r);
        printf("Updated Balance: %.2f\n\n", acc->balance);
    } while (askYesNo("Withdraw another amount? (Y/N): "));
    printf("\n");
}

static const char *currencyNames[6] = {
    "Philippine Peso (PHP)", "United States Dollar (USD)", "Japanese Yen (JPY)",
    "British Pound Sterling (GBP)", "Euro (EUR)", "Chinese Yuan Renminbi (CNY)"
};

static void currEx(const double rates[6]) {
    int src, dst, i;
    double amount, inPhp, exchanged;
    int okSrc, okAmt, okDst;
    printf("Foreign Currency Exchange\nSource Currency Option:\n");
    for (i = 0; i < 6; i++) printf("[%d] %s\n", i + 1, currencyNames[i]);
    okSrc = promptInt("Source Currency (1-6): ", &src);
    okAmt = promptAmount("Source Amount: ", &amount);
    printf("\nExchanged Currency Options:\n");
    for (i = 0; i < 6; i++) printf("[%d] %s\n", i + 1, currencyNames[i]);
    okDst = promptInt("Exchange Currency (1-6): ", &dst);
    if (okSrc && okDst && okAmt && src >= 1 && src <= 6 && dst >= 1 && dst <= 6 && amount >= 0.0) {
        inPhp = amount * rates[src - 1];
        exchanged = inPhp / rates[dst - 1];
        printf("\n***\nSource Currency = %s\nSource Amount = %.2f\nExchanged Currency = %s\nExchange Amount = %.2f\n\n",
               currencyNames[src - 1], amount, currencyNames[dst - 1], exchanged);
    } else printf("\n***\nInvalid currency selection.\n\n");
}

static void recordCurrEx(double rates[6]) {
    int cur, i;
    double rate;
    printf("Record Exchange Rate\n");
    for (i = 0; i < 6; i++) printf("[%d] %s\n", i + 1, currencyNames[i]);
    printf("\n");
    if (promptInt("Select Foreign Currency: ", &cur) && promptAmount("Exchange Rate: ", &rate) &&
        cur >= 1 && cur <= 6 && rate > 0.0) {
        rates[cur - 1] = rate;
        printf("\n***\nSelect Foreign Currency: %d\nExchange Rate: %.2f\n\n", cur, rate);
    } else printf("\n***\nInvalid input. Rate not recorded.\n\n");
}

static void showInterest(Bank *bank) {
    Account *acc;
    int days, day;
    double running, daily;
    printf("Show Interest Amount\n");
    acc = askAccount(bank);
    if (!acc) return;
    printf("Account Name: %s\nCurrent Balance: %.2f\nCurrency: PHP\nInterest Rate: 5%%\n", acc->name, acc->balance);
    if (!promptInt("Total Number of Days: ", &days) || days < 1) { printf("\nError: Invalid number of days.\n\n"); return; }
    printf("\nDay\tInterest\tBalance\n");
    running = acc->balance;
    for (day = 1; day <= days; day++) {
        daily = running * (ANNUAL_RATE / 365.0);
        running += daily;
        printf("%d\t%.2f\t\t%.2f\n", day, daily, running);
    }
    printf("\n\n");
}

static void loadFile(const char *csvPath, Dataset *ds) {
    Dataset tmp;
    char err[256], a[32], b[32], c[32], d[32], e[32];
    printf("\nProcessing dataset...\n");
    if (!loadDataset(csvPath, "validation_log.txt", &tmp, err)) { printf("Unable to load data: %s\n\n", err); return; }
    if (tmp.total == 0) { printf("Unable to load data: no rows found\n\n"); free(tmp.tx); return; }
    formatCount(tmp.total, a); formatCount(tmp.php, b); formatCount(tmp.nonPhp, c);
    formatCount(tmp.errors, d); formatCount(tmp.imputed, e);
    printf("(%s rows loaded, %s filtered for PHP currency)\n", a, b);
    printf("Excluded non-PHP rows: %s | Rows with errors removed: %s | Balances imputed: %s\n", c, d, e);
    if (tmp.errors > 0 || tmp.imputed > 0) printf("Details written to validation_log.txt\n");
    printf("\n");
    free(ds->tx);
    *ds = tmp;
}

static void generateReports(const char *csvPath, Dataset *ds) {
    int choice;
    while (1) {
        printf("Generate Reports\n[1] Load the file\n[2] Generate Reports\n[0] Back\n");
        if (!promptInt("Enter choice: ", &choice)) choice = -1;
        if (choice == 1) loadFile(csvPath, ds);
        else if (choice == 2) {
            if (!ds->loaded || ds->count == 0) printf("\nPlease load the file first (option 1).\n\n");
            else {
                printf("\nGenerating reports...\nOutputs saved to individual files...\n\n");
                generateAll(ds);
            }
        } else if (choice == 0) { printf("\n"); return; }
        else printf("\nInvalid Choice!\n\n");
    }
}

int main(int argc, char *argv[]) {
    const char *csvPath = (argc > 1) ? argv[1] : DEFAULT_CSV;
    Bank bank = {NULL, 0, 0};
    Dataset ds;
    double exchangeRates[6] = {1.0, 52.0, 0.45, 65.0, 55.0, 7.5};   /* PHP, USD, JPY, GBP, EUR, CNY */

    memset(&ds, 0, sizeof ds);
    loadBankFromFile(csvPath, &bank);

    while (1) {
        switch (mainMenu()) {
            case 1: registerAcc(&bank, csvPath); break;
            case 2: depositAmt(&bank, csvPath); break;
            case 3: withdrawAmt(&bank, csvPath); break;
            case 4: currEx(exchangeRates); break;
            case 5: recordCurrEx(exchangeRates); break;
            case 6: showInterest(&bank); break;
            case 7: generateReports(csvPath, &ds); break;
            case 0:
                printf("Goodbye!\n");
                free(bank.list);
                free(ds.tx);
                return 0;
            default: printf("Invalid Choice!\n\n");
        }
    }
}
