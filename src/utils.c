#include <fakeLisp/common.h>
#include <fakeLisp/ctype.h>
#include <fakeLisp/opcode.h>
#include <fakeLisp/readline.h>
#include <fakeLisp/symbol.h>
#include <fakeLisp/utils.h>
#include <fakeLisp/zmalloc.h>

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <windows.h>

#include <direct.h>
#include <io.h>
#include <libloaderapi.h>
#include <process.h>
#include <timeapi.h>

#define getcwd _getcwd
#define chdir _chdir
#define strtok_r strtok_s

#define S_ISREG(m) ((S_IFMT & m) == S_IFREG)
#define S_ISDIR(m) ((S_IFMT & m) == S_IFDIR)

#define R_OK 4
#define W_OK 2
#define F_OK 0

#define access _access

#define REALPATH(filename, path_buf, size) _fullpath(path_buf, filename, size)
#define MKDIR _mkdir
#define RELPATH_START_INDEX 1

static inline int setenv(const char *name, const char *value, int overwrite) {
    if (!overwrite) {
        size_t envsize = 0;
        int errcode = getenv_s(&envsize, NULL, 0, name);
        if (errcode || envsize)
            return errcode;
    }
    return _putenv_s(name, value);
}

static inline int unsetenv(const char *name) { return _putenv_s(name, ""); }
#else
#include <unistd.h>

#define MKDIR(dir) mkdir(dir, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH)
#define REALPATH(filename, path_buf, size) realpath(filename, path_buf)
#define RELPATH_START_INDEX 0
#endif

char *fklSysgetcwd(void) {
    char path_buf[FKL_PATH_MAX];
    const char *r = getcwd(path_buf, sizeof(path_buf));
    if (r == NULL)
        return NULL;
    return fklZstrdup(r);
}

int fklChdir(const char *dir) { return chdir(dir); }

double fklStringToDouble(const FklString *str) { return atof(str->str); }

size_t fklWriteDoubleToBuf(char *buf, size_t max, double f64) {
    size_t size = snprintf(buf, 64, FKL_DOUBLE_FMT, f64);
    if (buf[strspn(buf, "-0123456789")] == '\0') {
        buf[size++] = '.';
        buf[size++] = '0';
    }
    return size;
}

size_t fklPrintDouble(double k, FILE *fp) {
    char buf[64] = { 0 };
    size_t s = fklWriteDoubleToBuf(buf, 64, k);
    fputs(buf, fp);
    return s;
}

FklString *fklIntToString(int64_t num) {
    char numString[256] = { 0 };
    int lenOfNum = snprintf(numString, 256, "%" PRId64 "", num);
    FklString *tmp = fklCreateString(lenOfNum, numString);
    return tmp;
}

char *fklIntToCstr(int64_t num) {
    char numString[256] = { 0 };
    snprintf(numString, 256, "%" PRId64 "", num);
    return fklZstrdup(numString);
}

int fklPower(int first, int second) {
    int i;
    int result = 1;
    for (i = 0; i < second; i++)
        result = result * first;
    return result;
}

int fklIsValidCharBuf(const char *str, size_t len) {
    if (len == 0)
        return 0;
    if (fklIsAlpha(str[0]) && len > 1)
        return 0;
    if (str[0] == '\\') {
        if (len < 2)
            return 1;
        if (fklToUpper(str[1]) == 'X') {
            if (len < 3 || len > 4)
                return 0;
            for (size_t i = 2; i < len; i++)
                if (!fklIsXDigit(str[i]))
                    return 0;
        } else if (str[1] == '0') {
            if (len > 5)
                return 0;
            if (len > 2) {
                for (size_t i = 2; i < len; i++)
                    if (!fklIsDigit(str[i]) || str[i] > '7')
                        return 0;
            }
        } else if (fklIsDigit(str[1])) {
            if (len > 4)
                return 0;
            for (size_t i = 1; i < len; i++)
                if (!fklIsDigit(str[i]))
                    return 0;
        }
    }
    return 1;
}

int fklCharBufToChar(const char *buf, size_t len) {
    int ch = 0;
    if (buf[0] != '\\')
        return buf[0];
    if (!(--len))
        return '\\';
    buf++;
    if (fklToUpper(buf[0]) == 'X' && fklIsXDigit(buf[1])) {
        for (size_t i = 1; i < len && fklIsXDigit(buf[i]); i++)
            ch = ch * 16
               + (fklIsDigit(buf[i]) ? buf[i] - '0'
                                     : (fklToUpper(buf[i]) - 'A' + 10));
    } else if (fklIsNumberCharBuf(buf, len)) {
        if (fklIsHexInt(buf, len))
            for (size_t i = 2; i < len && fklIsXDigit(buf[i]); i++)
                ch = ch * 16
                   + (fklIsDigit(buf[i]) ? buf[i] - '0'
                                         : (fklToUpper(buf[i]) - 'A' + 10));
        else if (fklIsOctInt(buf, len))
            for (size_t i = 1; i < len && fklIsDigit(buf[i]) && buf[i] < '8';
                    i++)
                ch = ch * 8 + buf[i] - '0';
        else
            for (size_t i = 0; i < len && fklIsDigit(buf[i]); i++)
                ch = ch * 10 + buf[i] - '0';
    } else {
        static const char *escapeChars = FKL_ESCAPE_CHARS;
        static const char *escapeCharsTo = FKL_ESCAPE_CHARS_TO;
        int ch = fklToUpper(*(buf));
        for (size_t i = 0; escapeChars[i]; i++) {
            if (ch == escapeChars[i]) {
                return escapeCharsTo[i];
            };
        }
        return *buf;
    }
    return ch;
}

int fklIsNumberCharBuf(const char *buf, size_t len) {
    return fklIsDecInt(buf, len) || fklIsOctInt(buf, len)
        || fklIsHexInt(buf, len) || fklIsDecFloat(buf, len)
        || fklIsHexFloat(buf, len);
}

int fklIsNumberString(const FklString *str) {
    return fklIsNumberCharBuf(str->str, str->size);
}

int fklIsNumberCstr(const char *objStr) {
    size_t len = strlen(objStr);
    if (len == 0)
        return 0;
    size_t i = (*objStr == '-' || *objStr == '+') ? 1 : 0;
    int hasDot = 0;
    int hasExp = 0;
    if (i && !fklIsDigit(objStr[1])) {
        return 0;
    } else {
        if (!strncmp(objStr + i, "0x", 2) || !strncmp(objStr + i, "0X", 2)) {
            for (i += 2; i < len; i++) {
                if (objStr[i] == '.') {
                    if (hasDot) {
                        return 0;
                    } else {
                        hasDot = 1;
                    }
                } else if (!fklIsXDigit(objStr[i])) {
                    if (fklToUpper(objStr[i]) == 'P') {
                        if (i < 3 || hasExp || i > (len - 2))
                            return 0;
                        hasExp = 1;
                    } else
                        return 0;
                }
            }
        } else {
            for (; i < len; i++) {
                if (objStr[i] == '.') {
                    if (hasDot)
                        return 0;
                    else
                        hasDot = 1;
                } else if (!fklIsDigit(objStr[i])) {
                    if (fklToUpper(objStr[i]) == 'E') {
                        if (i < 1 || hasExp || i > (len - 2))
                            return 0;
                        hasExp = 1;
                    } else
                        return 0;
                }
            }
        }
    }
    return 1;
}

unsigned int fklGetByteNumOfUtf8(const uint8_t *byte, size_t max) {
#define UTF8_ASCII (0x80)
#define UTF8_M (0xC0)
    if (byte[0] < UTF8_ASCII)
        return 1;
    else if (byte[0] < UTF8_M)
        return 7;
#undef UTF8_ASCII
#undef UTF8_M
    static struct {
        uint8_t a;
        uint8_t b;
        uint32_t min;
    } utf8bits[] = {
        {
            0x7F,
            0x7F,
            0x00000000,
        },
        {
            0xDF,
            0x1F,
            0x00000080,
        },
        {
            0xEF,
            0x0F,
            0x00000800,
        },
        {
            0xF7,
            0x07,
            0x00010000,
        },
        {
            0xFB,
            0x03,
            0x00200000,
        },
        {
            0xFD,
            0x01,
            0x04000000,
        },
    };
    unsigned int i = 0;
    for (; i < 6; i++) {
        if ((byte[0] | utf8bits[i].a) == utf8bits[i].a)
            break;
    }
    if (i >= max || i == 6) {
        return 7;
    } else {
#define UTF8_REST_HEAD_MASK (0xC0)
#define UTF8_REST_HEAD_BITS (0x80)
        // check rest
        for (size_t j = 1; j < i; j++) {
            if ((byte[i] & UTF8_REST_HEAD_MASK) != UTF8_REST_HEAD_BITS)
                return 7;
        }
#undef UTF8_REST_BITS
#undef UTF8_REST_MASK
#define UTF8_M_BITS (0x3F)
        uint32_t sum = ((utf8bits[i].b & byte[0]) << (i * 6))
                     + (byte[1] & UTF8_M_BITS << ((i - 1) * 6));
#undef UTF8_M_BITS
        uint32_t min = utf8bits[i].min;
        if (sum < min) {
            return 7;
        } else {
            return i + 1;
        }
    }
}

void fklPrintCharLiteral(int chr, FILE *out) {
    FklStrBuilder builder = { 0 };
    fklInitStrBuilderFp(&builder, out, NULL);
    fklPrintCharLiteral2(chr, &builder);
}

void fklPrintCharLiteral2(int chr, FklStrBuilder *build) {
    fklStrBuilderPuts(build, "#\\");
    if (chr == ' ')
        fklStrBuilderPuts(build, "\\s");
    else if (chr == '\0')
        fklStrBuilderPuts(build, "\\0");
    else if (fklStrBuilderPutEscSeq(build, chr))
        ;
    else if (fklIsGraph(chr)) {
        if (chr == '\\')
            fklStrBuilderPuts(build, "\\");
        else
            fklStrBuilderFmt(build, "%c", chr);
    } else {
        uint8_t j = (uint8_t)chr;
        fklStrBuilderFmt(build, "\\x%02X", j);
    }
}

static inline int check_file_ext(const char *filename, const char *ext) {
    size_t i = strlen(filename);
    for (; i > 0 && filename[i - 1] != '.'; i--)
        ;
    return i > 0 && !strcmp(filename + i - 1, ext);
}

int fklIsScriptFile(const char *filename) {
    return check_file_ext(filename, FKL_SCRIPT_FILE_EXTENSION);
}

int fklIsByteCodeFile(const char *filename) {
    return check_file_ext(filename, FKL_BYTECODE_FILE_EXTENSION);
}

int fklIsPrecompileFile(const char *filename) {
    return check_file_ext(filename, FKL_PRE_COMPILE_FILE_EXTENSION);
}

void *fklCopyMemory(const void *pm, size_t size) {
    if (size == 0)
        return NULL;
    void *tmp = (void *)fklZmalloc(size);
    FKL_ASSERT(tmp);
    if (pm != NULL)
        memcpy(tmp, pm, size);
    return tmp;
}

char *fklRealpath(const char *filename) {
    char path_buf[FKL_PATH_MAX];
    const char *r = REALPATH(filename, path_buf, sizeof(path_buf));
    if (r == NULL)
        return NULL;
    return fklZstrdup(path_buf);
}

// steal from musl
char *fklDupDir(const char *filename) {
    if (!filename || !*filename)
        return fklZstrdup(".");
    size_t i = strlen(filename) - 1;

    for (; filename[i] == FKL_PATH_SEPARATOR; i--) {
        if (!i)
            return fklZstrdup(FKL_PATH_SEPARATOR_STR);
    }

    for (; filename[i] != FKL_PATH_SEPARATOR; i--) {
        if (!i)
            return fklZstrdup(".");
    }

    for (; filename[i] == FKL_PATH_SEPARATOR; i--) {
        if (!i)
            return fklZstrdup(FKL_PATH_SEPARATOR_STR);
    }

    size_t len = i + 1;
    char *tmp = (char *)fklZmalloc((len + 2) * sizeof(char));
    FKL_ASSERT(tmp);
    tmp[len] = '\0';
    memcpy(tmp, filename, len);
    return tmp;
}

char *fklTruncDir(char *path) {
    char *pos = strrchr(path, FKL_PATH_SEPARATOR);
    if (pos != path) {
        *pos = '\0';
    }
    return path;
}

char *fklRelpath(const char *start, const char *path) {
    char rp[FKL_PATH_MAX] = { 0 };

    char *c_start = fklZstrdup(start);
    char *c_path = fklZstrdup(path);

    size_t start_part_count = 0;
    size_t path_part_count = 0;

    char **start_parts =
            fklSplit(c_start, FKL_PATH_SEPARATOR_STR, &start_part_count);
    char **path_parts =
            fklSplit(c_path, FKL_PATH_SEPARATOR_STR, &path_part_count);
    FKL_ASSERT(start_parts && path_parts);

    size_t length = (start_part_count < path_part_count) ? start_part_count
                                                         : path_part_count;
    size_t common_prefix_len = 0;

    size_t index = RELPATH_START_INDEX;
    for (; index < length; index++) {
        if (!strcmp(start_parts[index], path_parts[index]))
            common_prefix_len = index + 1;
        else
            break;
    }
    char *trp = NULL;

#ifdef _WIN32
    if (length) {
        char *start_drive = start_parts[0];
        char *path_drive = path_parts[0];

        while (*start_drive && fklIsSpace(*start_drive))
            start_drive++;

        while (*path_drive && fklIsSpace(*path_drive))
            path_drive++;

        if (fklToUpper(*start_drive) != fklToUpper(*path_drive))
            goto exit;
    }
    if (!common_prefix_len)
        goto exit;
#endif

    if (common_prefix_len == (length - RELPATH_START_INDEX)
            && start_part_count == path_part_count) {
        trp = fklZstrdup(".");
        goto exit;
    }
    for (index = common_prefix_len; index < start_part_count; index++)
        if (start_part_count > 0)
            strcat(rp, FKL_PATH_UPPER_DIR);
    for (index = common_prefix_len; index < path_part_count - 1; index++) {
        strcat(rp, path_parts[index]);
        strcat(rp, FKL_PATH_SEPARATOR_STR);
    }
    if (path_parts != NULL)
        strcat(rp, path_parts[path_part_count - 1]);
    trp = fklZstrdup(rp);
exit:
    fklZfree(c_start);
    fklZfree(c_path);
    fklZfree(start_parts);
    fklZfree(path_parts);
    return trp;
}

char **fklSplit(char *str, const char *divstr, size_t *pcount) {
    int count = 0;
    char *context = NULL;
    char *pNext = NULL;
    char **str_slices = NULL;
    pNext = strtok_r(str, divstr, &context);
    while (pNext != NULL) {
        char **tstrArry =
                (char **)fklZrealloc(str_slices, (count + 1) * sizeof(char *));
        FKL_ASSERT(tstrArry);
        str_slices = tstrArry;
        str_slices[count++] = pNext;
        pNext = strtok_r(NULL, divstr, &context);
    }
    *pcount = count;
    return str_slices;
}

char *fklStrTok(char *str, const char *divstr, char **context) {
    return strtok_r(str, divstr, context);
}

char *fklTrim(char *str) {
    for (; *str && fklIsSpace(*str); str++)
        ;
    char *end = &str[strlen(str) - 1];
    for (; *end && end >= str; end--)
        if (fklIsSpace(*end))
            *end = '\0';
    return str;
}

size_t fklCountCharInBuf(const char *buf, size_t n, char c) {
    size_t num = 0;
    for (size_t i = 0; i < n; i++)
        if (buf[i] == c)
            num++;
    return num;
}

char *fklStrCat(char *s1, const char *s2) {
    s1 = (char *)fklZrealloc(s1, (strlen(s1) + strlen(s2) + 1) * sizeof(char));
    FKL_ASSERT(s1);
    strcat(s1, s2);
    return s1;
}

char *fklStrstr(const char *haystack, const char *needle) {
    return strstr(haystack, needle);
}

char *fklStrrstr(const char *haystack, const char *needle) {
    if (haystack == NULL)
        return NULL;
    if (needle == NULL)
        return NULL;

    size_t needle_len = strlen(needle);
    size_t haystack_len = strlen(haystack);

    if (needle_len == 0)
        return (char *)haystack;

    if (haystack_len < needle_len)
        return NULL;

    const char *p = haystack + haystack_len - needle_len;

    while (p >= haystack) {
        for (size_t i = 0; i < needle_len; i++)
            if (p[i] != needle[i])
                goto next;

        return (char *)p;

    next:
        p--;
    }

    return NULL;
}

char *fklStrEndWith(const char *str, const char *suffix) {
    if (str == NULL)
        return NULL;
    if (suffix == NULL)
        return NULL;

    size_t str_len = strlen(str);
    size_t suffix_len = strlen(suffix);

    if (suffix_len == 0)
        return NULL;
    if (str_len < suffix_len)
        return NULL;

    const char *suffix_pos = str + (str_len - suffix_len);

    if (strcmp(suffix_pos, suffix) != 0)
        return NULL;

    return (char *)suffix_pos;
}

int fklStrStartWith(const char *haystack, const char *needle) {
    if (haystack == needle)
        return 1;
    if (haystack == NULL)
        return 0;
    if (needle == NULL)
        return 0;
    size_t haystack_len = strlen(haystack);
    size_t needle_len = strlen(needle);

    if (haystack_len < needle_len)
        return 0;
    int r = memcmp(haystack, needle, needle_len);
    return r == 0;
}

char *fklCharBufToCstr(const char *buf, size_t size) {
    char *str = (char *)fklZmalloc((size + 1) * sizeof(char));
    FKL_ASSERT(str);
    size_t len = 0;
    for (size_t i = 0; i < size; i++) {
        if (!buf[i])
            continue;
        str[len] = buf[i];
        len++;
    }
    str[len] = '\0';
    char *tstr = (char *)fklZrealloc(str, (strlen(str) + 1) * sizeof(char));
    FKL_ASSERT(str);
    str = tstr;
    return str;
}

int fklIsI64AddOverflow(int64_t a, int64_t b) {
    int64_t sum = a + b;
    return (a < 0 && b < 0 && sum > 0) || (a > 0 && b > 0 && sum < 0);
}

int fklIsFixAddOverflow(int64_t a, int64_t b) {
    // `a` and `b` are always fix-ints here, so their sum fits in int64_t and
    // can be compared directly. Truncating the sum to FKL_FIX_INT_BITS first
    // misses e.g. FKL_FIX_INT_MIN + FKL_FIX_INT_MIN, whose low bits are 0.
    int64_t sum = a + b;
    return sum > FKL_FIX_INT_MAX || sum < FKL_FIX_INT_MIN;
}

int fklIsI64MulOverflow(int64_t a, int64_t b) {
    if (b == 0 || a == 0)
        return 0;
    if (a >= 0 && b >= 0)
        return (INT64_MAX / a) < b;
    if (a < 0 && b < 0)
        return (INT64_MAX / a) > b;
    if (a * b == INT64_MIN)
        return 0;
    int64_t t = a * b;
    t /= b;
    return a != t;
}

int fklIsFixMulOverflow(int64_t a, int64_t b) {
    if (a == 0 || b == 0)
        return 0;

    // `a` and `b` are fix-ints, so their product can be much wider than
    // int64_t. Check the sign of the product with divisions instead of
    // multiplying first, which would be signed overflow.
    int a_gt_0 = a > 0;
    int b_gt_0 = b > 0;
    if (a_gt_0 && b_gt_0) {
        return a > FKL_FIX_INT_MAX / b;
    } else if (a_gt_0 && !b_gt_0) {
        return b < FKL_FIX_INT_MIN / a;
    } else if (!a_gt_0 && b_gt_0) {
        return a < FKL_FIX_INT_MIN / b;
    } else {
        return a < FKL_FIX_INT_MAX / b;
    }
}

char *fklCastEscapeCharBuf(const char *str, size_t size, size_t *psize) {
    uint64_t strSize = 0;
    uint64_t memSize = FKL_MAX_STRING_SIZE;
    char *tmp;
    if (!memSize)
        tmp = NULL;
    else {
        tmp = (char *)fklZmalloc(memSize * sizeof(char));
        FKL_ASSERT(tmp);
    }
    for (size_t i = 0; i < size;) {
        int ch = 0;
        if (str[i] == '\\') {
            const char *backSlashStr = str + i;
            size_t len = 1;
            if (fklIsDigit(backSlashStr[len])) {
                if (backSlashStr[len] == '0') {
                    if (fklToUpper(backSlashStr[len + 1]) == 'X') {
                        for (len++; fklIsXDigit(backSlashStr[len]) && len < 5;
                                len++)
                            ;
                    } else {
                        for (; fklIsDigit(backSlashStr[len])
                                && backSlashStr[len] < '8' && len < 5;
                                len++)
                            ;
                    }
                } else {
                    for (; fklIsDigit(backSlashStr[len]) && len < 4; len++)
                        ;
                }
            } else if (fklToUpper(backSlashStr[len]) == 'X') {
                for (len++; fklIsXDigit(backSlashStr[len]) && len < 4; len++)
                    ;
            } else {
                len++;
            }
            ch = fklCharBufToChar(backSlashStr, len);
            i += len;
        } else {
            ch = str[i++];
        }
        strSize++;
        if (strSize > memSize - 1) {
            char *ttmp = (char *)fklZrealloc(tmp,
                    (memSize + FKL_MAX_STRING_SIZE) * sizeof(char));
            FKL_ASSERT(tmp);
            tmp = ttmp;
            memSize += FKL_MAX_STRING_SIZE;
        }
        tmp[strSize - 1] = (char)ch;
    }
    *psize = strSize;
    return tmp;
}

int fklIsRegFile(const char *p) {
    struct stat buf;
    stat(p, &buf);
    return S_ISREG(buf.st_mode);
}

int fklIsDirectory(const char *p) {
    struct stat buf;
    stat(p, &buf);
    return S_ISDIR(buf.st_mode);
}

int fklIsAccessibleDirectory(const char *p) {
    return !access(p, R_OK) && fklIsDirectory(p);
}

int fklIsAccessibleRegFile(const char *p) {
    return !access(p, R_OK) && fklIsRegFile(p);
}

int fklMkdir(const char *dir) { return MKDIR(dir); }

int fklRewindStream(FILE *fp, const char *buf, ssize_t len) {
    if (fp == stdin) {
        for (size_t i = len; i > 0; i--) {
            if (ungetc(buf[i - 1], fp) == -1)
                return -1;
        }
        return 0;
    }
    return fseek(fp, (long)-len, SEEK_CUR);
}

int fklIsDecInt(const char *cstr, size_t maxLen) {
    // [-+]?(0|[1-9]\d*)
    if (!maxLen)
        return 0;
    size_t idx = 0;
    if (cstr[idx] == '-' || cstr[idx] == '+')
        idx++;
    if (cstr[idx] == '0') {
        if (idx + 1 == maxLen)
            return 1;
        else
            return 0;
    }
    if (fklIsDigit(cstr[idx]) && cstr[idx] != '0')
        idx++;
    else
        return 0;
    for (; idx < maxLen; idx++)
        if (!fklIsDigit(cstr[idx]))
            return 0;
    return 1;
}

int fklIsOctInt(const char *cstr, size_t maxLen) {
    // [-+]?0[0-7]+
    if (maxLen < 2)
        return 0;
    size_t idx = 0;
    if (cstr[idx] == '-' || cstr[idx] == '+')
        idx++;
    if (maxLen - idx < 2)
        return 0;
    if (cstr[idx] == '0')
        idx++;
    else
        return 0;
    for (; idx < maxLen; idx++)
        if (cstr[idx] < '0' || cstr[idx] > '7')
            return 0;
    return 1;
}

int fklIsHexInt(const char *cstr, size_t maxLen) {
    // [-+]?0[xX][0-9a-fA-F]+
    if (maxLen < 3)
        return 0;
    size_t idx = 0;
    if (cstr[idx] == '-' || cstr[idx] == '+')
        idx++;
    if (maxLen - idx < 3)
        return 0;
    if (cstr[idx] == '0')
        idx++;
    else
        return 0;
    if (cstr[idx] == 'x' || cstr[idx] == 'X')
        idx++;
    else
        return 0;
    for (; idx < maxLen; idx++)
        if (!fklIsXDigit(cstr[idx]))
            return 0;
    return 1;
}

int fklIsDecFloat(const char *cstr, size_t maxLen) {
    // [-+]?(\.\d+([eE][-+]?\d+)?|\d+(\.\d*([eE][-+]?\d+)?|[eE][-+]?\d+))
    if (maxLen < 2)
        return 0;
    size_t idx = 0;
    if (cstr[idx] == '-' || cstr[idx] == '+')
        idx++;
    if (maxLen - idx < 2)
        return 0;
    if (cstr[idx] == '.') {
        idx++;
        if (maxLen - idx < 1 || cstr[idx] == 'e' || cstr[idx] == 'E')
            return 0;
        goto after_dot;
    } else {
        size_t old_idx = idx;
        for (; idx < maxLen; idx++)
            if (!fklIsDigit(cstr[idx]))
                break;
        if (idx == maxLen || idx == old_idx)
            return 0;
        if (cstr[idx] == '.') {
            idx++;
        after_dot:
            for (; idx < maxLen; idx++)
                if (!fklIsDigit(cstr[idx]))
                    break;
            if (idx == maxLen)
                return 1;
            else if (cstr[idx] == 'e' || cstr[idx] == 'E')
                goto after_e;
            else
                return 0;
        } else if (cstr[idx] == 'e' || cstr[idx] == 'E') {
        after_e:
            idx++;
            if (cstr[idx] == '-' || cstr[idx] == '+')
                idx++;
            if (maxLen - idx < 1)
                return 0;
            for (; idx < maxLen; idx++)
                if (!fklIsDigit(cstr[idx]))
                    return 0;
        } else
            return 0;
    }
    return 1;
}

int fklIsHexFloat(const char *cstr, size_t maxLen) {
    // [-+]?0[xX](\.[0-9a-fA-F]+[pP][-+]?[0-9a-fA-F]+|[0-9a-fA-F]+(\.[0-9a-fA-F]*[pP][-+]?[0-9a-fA-F]+|[pP][-+]?[0-9a-fA-F]+))
    if (maxLen < 5)
        return 0;
    size_t idx = 0;
    if (cstr[idx] == '-' || cstr[idx] == '+')
        idx++;
    if (maxLen - idx < 5)
        return 0;
    if (cstr[idx] == '0')
        idx++;
    else
        return 0;
    if (cstr[idx] == 'x' || cstr[idx] == 'X')
        idx++;
    else
        return 0;
    if (cstr[idx] == '.') {
        idx++;
        if (maxLen - idx < 3 || cstr[idx] == 'p' || cstr[idx] == 'P')
            return 0;
        goto after_dot;
    } else {
        for (; idx < maxLen; idx++)
            if (!fklIsXDigit(cstr[idx]))
                break;
        if (idx == maxLen)
            return 0;
        if (cstr[idx] == '.') {
            idx++;
        after_dot:
            for (; idx < maxLen; idx++)
                if (!fklIsXDigit(cstr[idx]))
                    break;
            if (idx == maxLen)
                return 0;
            else if (cstr[idx] == 'p' || cstr[idx] == 'P')
                goto after_p;
            else
                return 0;
        } else if (cstr[idx] == 'p' || cstr[idx] == 'P') {
        after_p:
            idx++;
            if (cstr[idx] == '-' || cstr[idx] == '+')
                idx++;
            if (maxLen - idx < 1)
                return 0;
            for (; idx < maxLen; idx++)
                if (!fklIsXDigit(cstr[idx]))
                    return 0;
        } else
            return 0;
    }
    return 1;
}

int fklIsAllDigit(const char *cstr, size_t len) {
    for (const char *end = cstr + len; cstr < end; cstr++)
        if (!fklIsDigit(*cstr))
            return 0;
    return 1;
}

int fklIsFloat(const char *cstr, size_t maxLen) {
    return fklIsDecFloat(cstr, maxLen) || fklIsHexFloat(cstr, maxLen);
}

int64_t fklStringToInt(const char *cstr, size_t maxLen, int *base) {
    if (base) {
        if (fklIsDecInt(cstr, maxLen))
            return strtoll(cstr, NULL, (*base = 10));
        else if (fklIsHexInt(cstr, maxLen))
            return strtoll(cstr, NULL, (*base = 16));
        else
            return strtoll(cstr, NULL, (*base = 8));
    } else {
        if (fklIsDecInt(cstr, maxLen))
            return strtoll(cstr, NULL, 10);
        else if (fklIsHexInt(cstr, maxLen))
            return strtoll(cstr, NULL, 16);
        else
            return strtoll(cstr, NULL, 8);
    }
}

int fklGetDelim(FILE *fp, FklStrBuf *b, int d) {
    int c = EOF;
    while ((c = fgetc(fp)) != EOF) {
        fklStrBufPutc(b, c);
        if (c == d)
            break;
    }
    return c;
}

void fklStoreHistoryInStrBuf(FklStrBuf *buf, size_t offset) {
    char ch = buf->buf[offset];
    buf->buf[offset] = '\0';

    fklReadlineHistoryAdd(buf->buf);

    buf->buf[offset] = ch;
    fklStrBufMoveToFront(buf, offset);
}

int fklLoadLines(FklStringVector *lines, FILE *in) {
    FklStrBuf buf = { 0 };
    fklInitStrBuf(&buf);

    int ch = 0;
    do {
        ch = fklGetDelim(in, &buf, '\n');
        FklString *s = fklCreateString(buf.index, buf.buf);
        fklStringVectorPushBack2(lines, s);
        fklStrBufClear(&buf);
    } while (ch != EOF);

    fklUninitStrBuf(&buf);
    return 0;
}

const char *fklSysGetEnv(const char *name) { return getenv(name); }

int fklSysSetEnv(const char *name, const char *value, int overwrite) {
    return setenv(name, value, overwrite);
}

int fklSysUnsetEnv(const char *name) { return unsetenv(name); }

// ---------------------------------------------------------------------------
// abspath / normpath
//
// Mirrors CPython's os.path.abspath / os.path.normpath:
//
//     abspath(p) = normpath(p)                 if p is absolute
//                = normpath(join(getcwd(), p)) otherwise
//
// It is purely lexical: symbolic links are not resolved and the filesystem is
// only touched to read the current working directory. On Windows the native
// GetFullPathName() (via _fullpath(), see fklRealpath()) is used instead,
// matching CPython's ntpath.abspath; the lexical code is the fallback and is
// what non-Windows platforms use.
// ---------------------------------------------------------------------------

static FKL_ALWAYS_INLINE int is_path_sep(char c) {
#ifdef _WIN32
    return c == '/' || c == FKL_PATH_SEPARATOR;
#else
    return c == FKL_PATH_SEPARATOR;
#endif
}

static int is_abs_path(const char *path) {
    if (path == NULL || path[0] == '\0')
        return 0;
    if (is_path_sep(path[0]))
        return 1;
#ifdef _WIN32
    // drive-letter path, e.g. "C:\\dir" or "C:dir"
    if (((path[0] >= 'a' && path[0] <= 'z')
                || (path[0] >= 'A' && path[0] <= 'Z'))
            && path[1] == ':')
        return 1;
#endif
    return 0;
}

// Split the leading drive/root prefix, mirroring CPython's _Py_skiproot.
static void skip_root(const char *path, size_t *drvsize, size_t *rootsize) {
    FKL_ASSERT(drvsize != NULL);
    FKL_ASSERT(rootsize != NULL);

#ifndef _WIN32
    *drvsize = 0;
    if (!is_path_sep(path[0]))
        // relative path, e.g. "foo"
        *rootsize = 0;
    else if (!is_path_sep(path[1]) || is_path_sep(path[2]))
        // absolute path, e.g. "/foo", "///foo", "////foo"
        *rootsize = 1;
    else
        // exactly two leading slashes, e.g. "//foo"
        *rootsize = 2;
#else
    if (is_path_sep(path[0])) {
        if (is_path_sep(path[1])) {
            // device drives, e.g. \\.\device or \\?\device
            // UNC drives, e.g. \\server\share or \\?\UNC\server\share
            size_t idx;
            if (path[2] == '?' && is_path_sep(path[3])
                    && (path[4] == 'U' || path[4] == 'u')
                    && (path[5] == 'N' || path[5] == 'n')
                    && (path[6] == 'C' || path[6] == 'c')
                    && is_path_sep(path[7]))
                idx = 8;
            else
                idx = 2;
            while (!is_path_sep(path[idx]) && path[idx] != '\0')
                idx++;
            if (path[idx] == '\0') {
                *drvsize = idx;
                *rootsize = 0;
            } else {
                idx++;
                while (!is_path_sep(path[idx]) && path[idx] != '\0')
                    idx++;
                *drvsize = idx;
                if (path[idx] == '\0')
                    *rootsize = 0;
                else
                    *rootsize = 1;
            }
        } else {
            // relative path with root, e.g. "\Windows"
            *drvsize = 0;
            *rootsize = 1;
        }
    } else if (path[0] != '\0' && path[1] == ':') {
        *drvsize = 2;
        if (is_path_sep(path[2]))
            // absolute drive-letter path, e.g. X:\Windows
            *rootsize = 1;
        else
            // relative path with drive, e.g. X:Windows
            *rootsize = 0;
    } else {
        // relative path, e.g. Windows
        *drvsize = 0;
        *rootsize = 0;
    }
#endif
}

// Lexically normalize `path`, mirroring CPython's _Py_normpath_and_size:
// collapse repeated separators, drop "." components and resolve ".."
// textually (a leading ".." of a relative path is preserved).
// Returns a newly allocated string (fklZmalloc) or NULL if `path` is NULL.
static char *normpath(const char *path) {
    if (path == NULL)
        return NULL;

    size_t size = strlen(path);
    char *buf = (char *)fklZmalloc(size + 2);
    FKL_ASSERT(buf != NULL);
    memcpy(buf, path, size + 1);

    if (size == 0) {
        buf[0] = '.';
        buf[1] = '\0';
        return buf;
    }

    char *pEnd = &buf[size];
    char *p1 = buf;    // sequentially scanned address in the path
    char *p2 = buf;    // destination of a scanned character to be ljusted
    char *minP2 = buf; // the beginning of the destination range
    char lastC = '\0'; // the last ljusted character, p2[-1] in most cases

#define IS_END(x) ((x) == pEnd)
#define IS_SEP(x) (is_path_sep(*(x)))
#define SEP_OR_END(x) (IS_SEP(x) || IS_END(x))

    size_t drvsize = 0;
    size_t rootsize = 0;
    skip_root(buf, &drvsize, &rootsize);
    if (drvsize || rootsize) {
        // skip past root and update minP2
        p1 = &buf[drvsize + rootsize];
#ifdef _WIN32
        for (p2 = buf; p2 < p1; ++p2)
            if (*p2 == '/')
                *p2 = FKL_PATH_SEPARATOR;
#else
        p2 = p1;
#endif
        minP2 = p2 - 1;
        lastC = *minP2;
#ifdef _WIN32
        if (lastC != FKL_PATH_SEPARATOR)
            minP2++;
#endif
    }

    if (p1[0] == '.' && SEP_OR_END(&p1[1])) {
        // skip leading ".\"
        lastC = *++p1;
#ifdef _WIN32
        if (lastC == '/')
            lastC = FKL_PATH_SEPARATOR;
#endif
        while (IS_SEP(p1))
            p1++;
    }

    for (; !IS_END(p1); ++p1) {
        char c = *p1;
#ifdef _WIN32
        if (c == '/')
            c = FKL_PATH_SEPARATOR;
#endif
        if (lastC == FKL_PATH_SEPARATOR) {
            if (c == '.') {
                int sep_at_1 = SEP_OR_END(&p1[1]);
                int sep_at_2 = !sep_at_1 && SEP_OR_END(&p1[2]);
                if (sep_at_2 && p1[1] == '.') {
                    char *p3 = p2;
                    while (p3 != minP2 && *--p3 == FKL_PATH_SEPARATOR) {
                    }
                    while (p3 != minP2 && *(p3 - 1) != FKL_PATH_SEPARATOR)
                        --p3;
                    if (p2 == minP2
                            || (p3[0] == '.' && p3[1] == '.'
                                    && IS_SEP(&p3[2]))) {
                        // previous segment is also "../", append instead.
                        // a relative path does not absorb ".." at minP2.
                        *p2++ = '.';
                        *p2++ = '.';
                        lastC = '.';
                    } else if (p3[0] == FKL_PATH_SEPARATOR) {
                        // absolute path, so absorb segment
                        p2 = p3 + 1;
                    } else {
                        p2 = p3;
                    }
                    p1 += 1;
                } else if (sep_at_1) {
                    // "." component, skip it
                } else {
                    *p2++ = lastC = c;
                }
            } else if (c == FKL_PATH_SEPARATOR) {
                // repeated separator, skip it
            } else {
                *p2++ = lastC = c;
            }
        } else {
            *p2++ = lastC = c;
        }
    }
    *p2 = '\0';
    if (p2 != minP2) {
        while (--p2 != minP2 && *p2 == FKL_PATH_SEPARATOR)
            *p2 = '\0';
    } else {
        --p2;
    }

    if (p2 < buf) {
        // the whole path collapsed, normalize to "."
        buf[0] = '.';
        buf[1] = '\0';
    }

#undef SEP_OR_END
#undef IS_SEP
#undef IS_END

    return buf;
}

// Return an absolute, lexically normalized copy of `path`.
// On Windows this uses the native GetFullPathName() through fklRealpath(),
// which on that platform is backed by _fullpath() and therefore is already a
// purely lexical abspath (it does not resolve reparse points). The lexical
// implementation below is the fallback there and the only path elsewhere.
// The result is allocated with fklZmalloc and must be released with fklZfree.
// Returns NULL if `path` is NULL.
char *fklAbspath(const char *path) {
    if (path == NULL)
        return NULL;

#ifdef _WIN32
    // fklRealpath() -> _fullpath() -> GetFullPathNameW(): resolves "." / "..",
    // drive-relative paths and normalizes separators without touching symlinks.
    {
        char *r = fklRealpath(path);
        if (r != NULL)
            return r;
    }
#endif

    if (is_abs_path(path))
        return normpath(path);

    char *cwd = fklSysgetcwd();
    if (cwd == NULL)
        return NULL;

    size_t cwd_len = strlen(cwd);
    size_t path_len = strlen(path);
    char *joined = (char *)fklZmalloc(cwd_len + 1 + path_len + 1);
    FKL_ASSERT(joined != NULL);

    memcpy(joined, cwd, cwd_len);
    joined[cwd_len] = FKL_PATH_SEPARATOR;
    memcpy(joined + cwd_len + 1, path, path_len + 1);
    fklZfree(cwd);

    char *r = normpath(joined);
    fklZfree(joined);
    return r;
}

static int g_argc;
static char **g_argv;

void fklSetArgs(int argc, char *argv[]) {
    g_argc = argc;
    g_argv = argv;
}

char **fklGetArgs(int *argc) {
    *argc = g_argc;
    return g_argv;
}
