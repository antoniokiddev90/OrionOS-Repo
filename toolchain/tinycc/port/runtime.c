#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/time.h>

size_t orion_format_float(char *output, size_t capacity, long double value, char conversion, int precision, int alternate, int long_double_value, int *negative);

struct orion_stream {
    FILE *handle;
    int descriptor;
    int active;
    int owned;
};

static FILE stream_objects[24];
static struct orion_stream streams[24];
static int streams_ready;
FILE *stdin = &stream_objects[0];
FILE *stdout = &stream_objects[1];
FILE *stderr = &stream_objects[2];

int *__errno_location(void) {
    static int value;
    return &value;
}

static void initialize_streams(void) {
    if (streams_ready) return;
    streams_ready = 1;
    streams[0] = (struct orion_stream){stdin, 0, 1, 0};
    streams[1] = (struct orion_stream){stdout, 1, 1, 0};
    streams[2] = (struct orion_stream){stderr, 2, 1, 0};
}

static struct orion_stream *stream_record(FILE *stream) {
    initialize_streams();
    for (size_t i = 0; i < sizeof(streams) / sizeof(streams[0]); ++i)
        if (streams[i].active && streams[i].handle == stream) return &streams[i];
    return NULL;
}

static FILE *stream_create(int descriptor, int owned) {
    initialize_streams();
    for (size_t i = 3; i < sizeof(streams) / sizeof(streams[0]); ++i) {
        if (!streams[i].active) {
            streams[i] = (struct orion_stream){&stream_objects[i], descriptor, 1, owned};
            return streams[i].handle;
        }
    }
    return NULL;
}

static int write_all(int descriptor, const char *buffer, size_t length) {
    size_t used = 0;
    while (used < length) {
        ssize_t amount = write(descriptor, buffer + used, length - used);
        if (amount <= 0) return -1;
        used += (size_t)amount;
    }
    return 0;
}

static void emit_char(char *output, size_t capacity, size_t *used, char value) {
    if (*used < capacity) output[*used] = value;
    ++*used;
}

static void emit_text(char *output, size_t capacity, size_t *used, const char *text, size_t length) {
    for (size_t i = 0; i < length; ++i) emit_char(output, capacity, used, text[i]);
}

static size_t unsigned_digits(char *buffer, uint64_t value, unsigned base, int uppercase) {
    char reverse[65];
    size_t count = 0;
    do {
        unsigned digit = (unsigned)(value % base);
        reverse[count++] = (char)(digit < 10 ? '0' + digit : (uppercase ? 'A' : 'a') + digit - 10);
        value /= base;
    } while (value);
    for (size_t i = 0; i < count; ++i) buffer[i] = reverse[count - i - 1];
    return count;
}

static size_t format_output(char *output, size_t capacity, const char *format, va_list arguments) {
    size_t used = 0;
    while (*format) {
        if (*format != '%') {
            emit_char(output, capacity, &used, *format++);
            continue;
        }
        ++format;
        if (*format == '%') {
            emit_char(output, capacity, &used, *format++);
            continue;
        }
        int left = 0;
        int plus = 0;
        int space = 0;
        int alternate = 0;
        int zero = 0;
        for (;;) {
            if (*format == '-') left = 1;
            else if (*format == '+') plus = 1;
            else if (*format == ' ') space = 1;
            else if (*format == '#') alternate = 1;
            else if (*format == '0') zero = 1;
            else break;
            ++format;
        }
        int width = 0;
        if (*format == '*') {
            width = va_arg(arguments, int);
            ++format;
            if (width < 0) { left = 1; width = -width; }
        } else {
            while (*format >= '0' && *format <= '9') width = width * 10 + (*format++ - '0');
        }
        int precision = -1;
        if (*format == '.') {
            ++format;
            precision = 0;
            if (*format == '*') { precision = va_arg(arguments, int); ++format; }
            else while (*format >= '0' && *format <= '9') precision = precision * 10 + (*format++ - '0');
        }
        enum { LEN_DEFAULT, LEN_LONG, LEN_LLONG, LEN_SIZE, LEN_PTRDIFF, LEN_INTMAX, LEN_SHORT, LEN_CHAR, LEN_LONG_DOUBLE } length = LEN_DEFAULT;
        if (*format == 'h') { ++format; length = LEN_SHORT; if (*format == 'h') { ++format; length = LEN_CHAR; } }
        else if (*format == 'l') { ++format; length = LEN_LONG; if (*format == 'l') { ++format; length = LEN_LLONG; } }
        else if (*format == 'z') { ++format; length = LEN_SIZE; }
        else if (*format == 't') { ++format; length = LEN_PTRDIFF; }
        else if (*format == 'j') { ++format; length = LEN_INTMAX; }
        else if (*format == 'L') { ++format; length = LEN_LONG_DOUBLE; }
        char conversion = *format ? *format++ : 0;
        if (conversion == 's') {
            const char *text = va_arg(arguments, const char *);
            if (!text) text = "(null)";
            size_t text_length = strlen(text);
            if (precision >= 0 && text_length > (size_t)precision) text_length = (size_t)precision;
            size_t padding = width > (int)text_length ? (size_t)width - text_length : 0;
            if (!left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            emit_text(output, capacity, &used, text, text_length);
            if (left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            continue;
        }
        if (conversion == 'c') {
            char value = (char)va_arg(arguments, int);
            size_t padding = width > 1 ? (size_t)width - 1 : 0;
            if (!left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            emit_char(output, capacity, &used, value);
            if (left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            continue;
        }
        if (conversion == 'n') {
            int *target = va_arg(arguments, int *);
            if (target) *target = (int)used;
            continue;
        }
        if (conversion == 'f' || conversion == 'F' || conversion == 'e' || conversion == 'E' || conversion == 'g' || conversion == 'G' || conversion == 'a' || conversion == 'A') {
            if (length != LEN_LONG_DOUBLE) { errno = ENOSYS; return (size_t)-1; }
            long double value = va_arg(arguments, long double);
            int negative = 0;
            char text[8192];
            size_t n = orion_format_float(text, sizeof(text), value, conversion, precision, alternate, 1, &negative);
            if (n == (size_t)-1) return (size_t)-1;
            char sign = negative ? '-' : plus ? '+' : space ? ' ' : 0;
            size_t total = n + (sign != 0);
            size_t padding = width > (int)total ? (size_t)width - total : 0;
            if (!left && !zero) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            if (sign) emit_char(output, capacity, &used, sign);
            if (!left && zero) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, '0');
            emit_text(output, capacity, &used, text, n);
            if (left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            continue;
        }
        if (conversion == 'p') {
            uint64_t value = (uint64_t)(uintptr_t)va_arg(arguments, void *);
            char digits[65];
            size_t count = unsigned_digits(digits, value, 16, 0);
            size_t total = count + 2;
            size_t padding = width > (int)total ? (size_t)width - total : 0;
            if (!left && !zero) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            emit_text(output, capacity, &used, "0x", 2);
            if (!left && zero) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, '0');
            emit_text(output, capacity, &used, digits, count);
            if (left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            continue;
        }
        if (conversion == 'd' || conversion == 'i' || conversion == 'u' || conversion == 'o' || conversion == 'x' || conversion == 'X') {
            int signed_value = conversion == 'd' || conversion == 'i';
            int negative = 0;
            uint64_t value;
            if (signed_value) {
                int64_t number;
                if (length == LEN_LONG) number = va_arg(arguments, long);
                else if (length == LEN_LLONG || length == LEN_INTMAX) number = va_arg(arguments, long long);
                else if (length == LEN_SIZE) number = (int64_t)va_arg(arguments, ssize_t);
                else if (length == LEN_PTRDIFF) number = va_arg(arguments, ptrdiff_t);
                else number = va_arg(arguments, int);
                negative = number < 0;
                value = negative ? (uint64_t)(-(number + 1)) + 1 : (uint64_t)number;
            } else {
                if (length == LEN_LONG) value = va_arg(arguments, unsigned long);
                else if (length == LEN_LLONG || length == LEN_INTMAX) value = va_arg(arguments, unsigned long long);
                else if (length == LEN_SIZE) value = va_arg(arguments, size_t);
                else if (length == LEN_PTRDIFF) value = (uint64_t)va_arg(arguments, ptrdiff_t);
                else value = va_arg(arguments, unsigned int);
                if (length == LEN_SHORT) value = (unsigned short)value;
                if (length == LEN_CHAR) value = (unsigned char)value;
            }
            unsigned base = conversion == 'o' ? 8 : conversion == 'x' || conversion == 'X' ? 16 : 10;
            char digits[65];
            size_t count = value || precision != 0 ? unsigned_digits(digits, value, base, conversion == 'X') : 0;
            char sign = negative ? '-' : plus && signed_value ? '+' : space && signed_value ? ' ' : 0;
            char prefix[2];
            size_t prefix_count = 0;
            if (alternate && base == 8 && (!count || digits[0] != '0')) prefix[prefix_count++] = '0';
            if (alternate && base == 16 && value) { prefix[prefix_count++] = '0'; prefix[prefix_count++] = conversion == 'X' ? 'X' : 'x'; }
            size_t zeroes = precision > (int)count ? (size_t)precision - count : 0;
            size_t total = count + zeroes + prefix_count + (sign != 0);
            size_t padding = width > (int)total ? (size_t)width - total : 0;
            if (!left && !(zero && precision < 0)) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            if (sign) emit_char(output, capacity, &used, sign);
            emit_text(output, capacity, &used, prefix, prefix_count);
            if (!left && zero && precision < 0) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, '0');
            for (size_t i = 0; i < zeroes; ++i) emit_char(output, capacity, &used, '0');
            emit_text(output, capacity, &used, digits, count);
            if (left) for (size_t i = 0; i < padding; ++i) emit_char(output, capacity, &used, ' ');
            continue;
        }
        emit_char(output, capacity, &used, '%');
        if (conversion) emit_char(output, capacity, &used, conversion);
    }
    if (capacity) output[used < capacity ? used : capacity - 1] = 0;
    return used;
}

int vsnprintf(char *buffer, size_t capacity, const char *format, va_list arguments) {
    va_list copy;
    va_copy(copy, arguments);
    size_t length = format_output(buffer, capacity, format, copy);
    va_end(copy);
    return length > 0x7fffffffU ? -1 : (int)length;
}

int snprintf(char *buffer, size_t capacity, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    int result = vsnprintf(buffer, capacity, format, arguments);
    va_end(arguments);
    return result;
}

int sprintf(char *buffer, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    int result = vsnprintf(buffer, (size_t)-1, format, arguments);
    va_end(arguments);
    return result;
}

int vfprintf(FILE *stream, const char *format, va_list arguments) {
    struct orion_stream *record = stream_record(stream);
    if (!record) return -1;
    char buffer[4096];
    int length = vsnprintf(buffer, sizeof(buffer), format, arguments);
    if (length < 0) return -1;
    size_t amount = (size_t)length;
    if (amount >= sizeof(buffer)) amount = sizeof(buffer) - 1;
    if (write_all(record->descriptor, buffer, amount) != 0) return -1;
    return length;
}

int fprintf(FILE *stream, const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    int result = vfprintf(stream, format, arguments);
    va_end(arguments);
    return result;
}

FILE *fdopen(int descriptor, const char *mode) {
    (void)mode;
    return stream_create(descriptor, 1);
}

FILE *fopen(const char *path, const char *mode) {
    if (!path || !mode || !*mode) return NULL;
    int flags = O_RDONLY;
    if (mode[0] == 'w') flags = O_WRONLY | O_CREAT | O_TRUNC;
    else if (mode[0] == 'a') flags = O_WRONLY | O_CREAT | O_APPEND;
    if (strchr(mode, '+')) flags = (flags & ~(O_RDONLY | O_WRONLY)) | O_RDWR;
    int descriptor = open(path, flags, 0644);
    if (descriptor < 0) return NULL;
    FILE *stream = stream_create(descriptor, 1);
    if (!stream) { close(descriptor); return NULL; }
    return stream;
}

int fclose(FILE *stream) {
    struct orion_stream *record = stream_record(stream);
    if (!record) return -1;
    int result = record->owned ? close(record->descriptor) : 0;
    record->active = 0;
    return result;
}

int fflush(FILE *stream) {
    if (stream && !stream_record(stream)) return -1;
    return 0;
}

size_t fread(void *buffer, size_t size, size_t count, FILE *stream) {
    struct orion_stream *record = stream_record(stream);
    if (!record || !size || !count || count > (size_t)-1 / size) return 0;
    size_t wanted = size * count;
    size_t used = 0;
    while (used < wanted) {
        ssize_t amount = read(record->descriptor, (unsigned char *)buffer + used, wanted - used);
        if (amount <= 0) break;
        used += (size_t)amount;
    }
    return used / size;
}

size_t fwrite(const void *buffer, size_t size, size_t count, FILE *stream) {
    struct orion_stream *record = stream_record(stream);
    if (!record || !size || !count || count > (size_t)-1 / size) return 0;
    size_t amount = size * count;
    return write_all(record->descriptor, buffer, amount) == 0 ? count : 0;
}

int fseek(FILE *stream, long offset, int origin) {
    struct orion_stream *record = stream_record(stream);
    if (!record) return -1;
    return lseek(record->descriptor, (off_t)offset, origin) < 0 ? -1 : 0;
}

long ftell(FILE *stream) {
    struct orion_stream *record = stream_record(stream);
    if (!record) return -1;
    return (long)lseek(record->descriptor, 0, SEEK_CUR);
}

int fgetc(FILE *stream) {
    unsigned char value;
    return fread(&value, 1, 1, stream) == 1 ? value : EOF;
}

int fputc(int value, FILE *stream) {
    unsigned char byte = (unsigned char)value;
    return fwrite(&byte, 1, 1, stream) == 1 ? byte : EOF;
}

int fputs(const char *text, FILE *stream) {
    size_t length = strlen(text);
    return fwrite(text, 1, length, stream) == length ? 0 : EOF;
}

int remove(const char *path) {
    return unlink(path);
}

static unsigned long long parse_unsigned(const char *text, char **end, int base, int *negative) {
    const char *start = text;
    while (*text == ' ' || (*text >= '\t' && *text <= '\r')) ++text;
    *negative = 0;
    if (*text == '+' || *text == '-') { *negative = *text == '-'; ++text; }
    if (base == 0) {
        if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) { base = 16; text += 2; }
        else if (text[0] == '0') base = 8;
        else base = 10;
    } else if (base == 16 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) text += 2;
    const char *digits = text;
    unsigned long long value = 0;
    while (*text) {
        int digit = *text >= '0' && *text <= '9' ? *text - '0' : *text >= 'a' && *text <= 'z' ? *text - 'a' + 10 : *text >= 'A' && *text <= 'Z' ? *text - 'A' + 10 : base;
        if (digit >= base || digit < 0) break;
        value = value * (unsigned)base + (unsigned)digit;
        ++text;
    }
    if (end) *end = (char *)(text == digits ? start : text);
    return value;
}

unsigned long strtoul(const char *text, char **end, int base) {
    int negative;
    unsigned long long value = parse_unsigned(text, end, base, &negative);
    return negative ? (unsigned long)(0 - value) : (unsigned long)value;
}

unsigned long long strtoull(const char *text, char **end, int base) {
    int negative;
    unsigned long long value = parse_unsigned(text, end, base, &negative);
    return negative ? 0 - value : value;
}

long __isoc23_strtol(const char *text, char **end, int base) {
    return strtol(text, end, base);
}

unsigned long __isoc23_strtoul(const char *text, char **end, int base) {
    return strtoul(text, end, base);
}

unsigned long long __isoc23_strtoull(const char *text, char **end, int base) {
    return strtoull(text, end, base);
}

static long double parse_float(const char *text, char **end) {
    const char *start = text;
    while (*text == ' ' || (*text >= '\t' && *text <= '\r')) ++text;
    int negative = 0;
    if (*text == '+' || *text == '-') { negative = *text == '-'; ++text; }
    if ((text[0] == 'i' || text[0] == 'I') && (text[1] == 'n' || text[1] == 'N') && (text[2] == 'f' || text[2] == 'F')) {
        if (end) *end = (char *)(text + 3);
        return negative ? -1.0L / 0.0L : 1.0L / 0.0L;
    }
    int hexadecimal = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    if (hexadecimal) text += 2;
    unsigned base = hexadecimal ? 16 : 10;
    long double value = 0;
    int digits = 0;
    while (*text) {
        int digit = *text >= '0' && *text <= '9' ? *text - '0' : *text >= 'a' && *text <= 'f' ? *text - 'a' + 10 : *text >= 'A' && *text <= 'F' ? *text - 'A' + 10 : (int)base;
        if (digit >= (int)base) break;
        value = value * base + digit;
        ++text;
        ++digits;
    }
    int fractional = 0;
    if (*text == '.') {
        ++text;
        long double scale = hexadecimal ? 1.0L / 16.0L : 0.1L;
        while (*text) {
            int digit = *text >= '0' && *text <= '9' ? *text - '0' : *text >= 'a' && *text <= 'f' ? *text - 'a' + 10 : *text >= 'A' && *text <= 'F' ? *text - 'A' + 10 : (int)base;
            if (digit >= (int)base) break;
            value += digit * scale;
            scale /= base;
            ++text;
            ++fractional;
        }
    }
    if (!digits && !fractional) {
        if (end) *end = (char *)start;
        return 0;
    }
    char exponent_char = hexadecimal ? 'p' : 'e';
    if (*text == exponent_char || *text == exponent_char - 32) {
        ++text;
        int exponent_negative = 0;
        if (*text == '+' || *text == '-') { exponent_negative = *text == '-'; ++text; }
        int exponent = 0;
        while (*text >= '0' && *text <= '9') {
            if (exponent < 100000) exponent = exponent * 10 + (*text - '0');
            ++text;
        }
        if (exponent_negative) exponent = -exponent;
        unsigned factor = hexadecimal ? 2 : 10;
        while (exponent > 0) { value *= factor; --exponent; }
        while (exponent < 0) { value /= factor; ++exponent; }
    }
    if (end) *end = (char *)text;
    return negative ? -value : value;
}

long double strtold(const char *text, char **end) {
    return parse_float(text, end);
}

long double ldexpl(long double value, int exponent) {
    while (exponent > 0) { value *= 2.0L; --exponent; }
    while (exponent < 0) { value /= 2.0L; ++exponent; }
    return value;
}

static void swap_items(unsigned char *left, unsigned char *right, size_t size) {
    for (size_t i = 0; i < size; ++i) { unsigned char value = left[i]; left[i] = right[i]; right[i] = value; }
}

void qsort(void *base, size_t count, size_t size, int (*compare)(const void *, const void *)) {
    unsigned char *bytes = base;
    if (!bytes || !size || !compare || count < 2) return;
    for (size_t start = count / 2; start > 0; --start) {
        size_t root = start - 1;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= count) break;
            if (child + 1 < count && compare(bytes + child * size, bytes + (child + 1) * size) < 0) ++child;
            if (compare(bytes + root * size, bytes + child * size) >= 0) break;
            swap_items(bytes + root * size, bytes + child * size, size);
            root = child;
        }
    }
    for (size_t end = count - 1; end > 0; --end) {
        swap_items(bytes, bytes + end * size, size);
        size_t root = 0;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= end) break;
            if (child + 1 < end && compare(bytes + child * size, bytes + (child + 1) * size) < 0) ++child;
            if (compare(bytes + root * size, bytes + child * size) >= 0) break;
            swap_items(bytes + root * size, bytes + child * size, size);
            root = child;
        }
    }
}

void *memchr(const void *memory, int value, size_t count) {
    const unsigned char *bytes = memory;
    for (size_t i = 0; i < count; ++i) if (bytes[i] == (unsigned char)value) return (void *)(bytes + i);
    return NULL;
}

int memcmp(const void *left, const void *right, size_t count) {
    const unsigned char *a = left;
    const unsigned char *b = right;
    for (size_t i = 0; i < count; ++i) if (a[i] != b[i]) return (int)a[i] - (int)b[i];
    return 0;
}

void *memmove(void *destination, const void *source, size_t count) {
    unsigned char *to = destination;
    const unsigned char *from = source;
    if (to < from) for (size_t i = 0; i < count; ++i) to[i] = from[i];
    else if (to > from) for (size_t i = count; i > 0; --i) to[i - 1] = from[i - 1];
    return destination;
}

char *strrchr(const char *text, int value) {
    const char *found = NULL;
    do { if (*text == value) found = text; } while (*text++);
    return (char *)found;
}

char *strpbrk(const char *text, const char *set) {
    for (; *text; ++text) if (strchr(set, *text)) return (char *)text;
    return NULL;
}

char *getenv(const char *name) {
    (void)name;
    return NULL;
}

char *realpath(const char *path, char *resolved) {
    if (!path || !*path) return NULL;
    size_t capacity = 4096;
    int allocated = 0;
    if (!resolved) { resolved = malloc(capacity); if (!resolved) return NULL; allocated = 1; }
    char joined[4096];
    if (path[0] == '/') {
        size_t length = strlen(path);
        if (length >= sizeof(joined)) { if (allocated) free(resolved); return NULL; }
        memcpy(joined, path, length + 1);
    } else {
        char current[2048];
        if (!getcwd(current, sizeof(current))) { if (allocated) free(resolved); return NULL; }
        size_t current_length = strlen(current);
        size_t path_length = strlen(path);
        if (current_length + path_length + 2 > sizeof(joined)) { if (allocated) free(resolved); return NULL; }
        memcpy(joined, current, current_length);
        if (!current_length || joined[current_length - 1] != '/') joined[current_length++] = '/';
        memcpy(joined + current_length, path, path_length + 1);
    }
    size_t output = 0;
    resolved[output++] = '/';
    size_t position = 1;
    while (joined[position]) {
        while (joined[position] == '/') ++position;
        if (!joined[position]) break;
        size_t start = position;
        while (joined[position] && joined[position] != '/') ++position;
        size_t length = position - start;
        if (length == 1 && joined[start] == '.') continue;
        if (length == 2 && joined[start] == '.' && joined[start + 1] == '.') {
            if (output > 1) { while (output > 1 && resolved[output - 1] != '/') --output; if (output > 1) --output; }
            continue;
        }
        if (output > 1) resolved[output++] = '/';
        if (output + length >= capacity) { if (allocated) free(resolved); return NULL; }
        memcpy(resolved + output, joined + start, length);
        output += length;
    }
    resolved[output] = 0;
    return resolved;
}

time_t time(time_t *result) {
    if (result) *result = (time_t)-1;
    errno = ENOSYS;
    return (time_t)-1;
}

struct tm *localtime(const time_t *value) {
    (void)value;
    errno = ENOSYS;
    return NULL;
}

int gettimeofday(struct timeval *value, void *timezone) {
    (void)timezone;
    if (!value) { errno = EINVAL; return -1; }
    errno = ENOSYS;
    return -1;
}

int sem_init(sem_t *semaphore, int shared, unsigned value) {
    (void)shared;
    memset(semaphore, 0, sizeof(*semaphore));
    *(unsigned *)semaphore = value;
    return 0;
}

int sem_wait(sem_t *semaphore) {
    (void)semaphore;
    return 0;
}

int sem_post(sem_t *semaphore) {
    (void)semaphore;
    return 0;
}

int sem_destroy(sem_t *semaphore) {
    (void)semaphore;
    return 0;
}

int execvp(const char *file, char *const arguments[]) {
    (void)file;
    (void)arguments;
    return -1;
}

char *strerror(int error) {
    switch (error < 0 ? -error : error) {
        case 0: return "Success";
        case 1: return "Operation not permitted";
        case 2: return "No such file or directory";
        case 9: return "Bad file descriptor";
        case 12: return "Out of memory";
        case 13: return "Permission denied";
        case 22: return "Invalid argument";
        case 28: return "No space left on device";
        case 34: return "Numerical result out of range";
        case 38: return "Function not implemented";
        case 75: return "Value too large for defined data type";
        default: return "Unknown error";
    }
}

void __assert_fail(const char *expression, const char *file, unsigned line, const char *function) {
    fprintf(stderr, "%s:%u: %s: Assertion `%s' failed.\n", file, line, function, expression);
    exit(127);
}

int dlclose(void *handle) {
    (void)handle;
    return -1;
}

void *dlopen(const char *file, int flags) {
    (void)file;
    (void)flags;
    return NULL;
}

void *dlsym(void *handle, const char *name) {
    (void)handle;
    (void)name;
    return NULL;
}

const char *dlerror(void) {
    return "dynamic loading is unsupported";
}

int tcc_run(void *state, int argc, char **argv) {
    (void)state;
    (void)argc;
    (void)argv;
    fputs("tcc: -run is unsupported on OrionOS\n", stderr);
    return 1;
}
