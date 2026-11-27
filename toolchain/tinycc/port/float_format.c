#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define FLOAT_TEXT_CAPACITY 8192

static int append_char(char *buffer, size_t capacity, size_t *length, char value) {
    if (*length + 1 >= capacity) return -1;
    buffer[(*length)++] = value;
    buffer[*length] = 0;
    return 0;
}

static int normalize_decimal(long double value, long double *mantissa) {
    int exponent = 0;
    if (value == 0.0L) {
        *mantissa = 0.0L;
        return 0;
    }
    while (value >= 10.0L) {
        value /= 10.0L;
        ++exponent;
    }
    while (value < 1.0L) {
        value *= 10.0L;
        --exponent;
    }
    *mantissa = value;
    return exponent;
}

static void round_decimal(char *buffer, size_t *length, int digit) {
    if (digit < 5) return;
    size_t position = *length;
    while (position) {
        char value = buffer[--position];
        if (value == '.') continue;
        if (value < '9') {
            buffer[position] = (char)(value + 1);
            return;
        }
        buffer[position] = '0';
    }
    for (size_t i = *length + 1; i > 0; --i) buffer[i] = buffer[i - 1];
    buffer[0] = '1';
    ++*length;
}

static int make_fixed(char *buffer, size_t capacity, long double value, int precision, int alternate, size_t *length) {
    long double mantissa;
    int exponent = normalize_decimal(value, &mantissa);
    *length = 0;
    buffer[0] = 0;
    if (exponent >= 0 && value != 0.0L) {
        for (int i = 0; i <= exponent; ++i) {
            int digit = (int)mantissa;
            if (digit < 0) digit = 0;
            if (digit > 9) digit = 9;
            if (append_char(buffer, capacity, length, (char)('0' + digit)) != 0) return -1;
            mantissa = (mantissa - digit) * 10.0L;
        }
    } else if (append_char(buffer, capacity, length, '0') != 0) {
        return -1;
    }
    if (precision || alternate) {
        if (append_char(buffer, capacity, length, '.') != 0) return -1;
    }
    int leading = exponent < 0 ? -exponent - 1 : 0;
    for (int i = 0; i < precision; ++i) {
        int digit = 0;
        if (exponent >= 0 || i >= leading) {
            digit = (int)mantissa;
            if (digit < 0) digit = 0;
            if (digit > 9) digit = 9;
            mantissa = (mantissa - digit) * 10.0L;
        }
        if (append_char(buffer, capacity, length, (char)('0' + digit)) != 0) return -1;
    }
    int next_digit = 0;
    if (exponent >= 0 || precision >= leading) {
        next_digit = (int)mantissa;
        if (next_digit < 0) next_digit = 0;
        if (next_digit > 9) next_digit = 9;
    }
    round_decimal(buffer, length, next_digit);
    return 0;
}

static int make_scientific(char *buffer, size_t capacity, long double value, int precision, int alternate, size_t *length, int *exponent_output) {
    long double mantissa;
    int exponent = normalize_decimal(value, &mantissa);
    *length = 0;
    buffer[0] = 0;
    int leading = (int)mantissa;
    if (leading < 0) leading = 0;
    if (leading > 9) leading = 9;
    if (append_char(buffer, capacity, length, (char)('0' + leading)) != 0) return -1;
    mantissa = (mantissa - leading) * 10.0L;
    if (precision || alternate) {
        if (append_char(buffer, capacity, length, '.') != 0) return -1;
    }
    for (int i = 0; i < precision; ++i) {
        int digit = (int)mantissa;
        if (digit < 0) digit = 0;
        if (digit > 9) digit = 9;
        if (append_char(buffer, capacity, length, (char)('0' + digit)) != 0) return -1;
        mantissa = (mantissa - digit) * 10.0L;
    }
    int next_digit = (int)mantissa;
    if (next_digit < 0) next_digit = 0;
    if (next_digit > 9) next_digit = 9;
    size_t expected = 1 + (precision || alternate ? 1 : 0) + (size_t)precision;
    round_decimal(buffer, length, next_digit);
    if (*length > expected) {
        for (size_t i = 1; i + 1 < *length; ++i) buffer[i] = buffer[i + 1];
        --*length;
        ++exponent;
    }
    *exponent_output = exponent;
    return 0;
}

static void trim_decimal(char *buffer, size_t *length) {
    size_t point = *length;
    for (size_t i = 0; i < *length; ++i) if (buffer[i] == '.') { point = i; break; }
    if (point == *length) return;
    while (*length > point + 1 && buffer[*length - 1] == '0') --*length;
    if (*length == point + 1) --*length;
    buffer[*length] = 0;
}

static void round_hex(char *buffer, size_t *length, int digit, int uppercase, int *exponent) {
    if (digit < 8) return;
    size_t position = *length;
    while (position > 2) {
        char value = buffer[--position];
        if (value == '.') continue;
        int maximum = uppercase ? 'F' : 'f';
        if (position == 2) {
            buffer[position] = '1';
            ++*exponent;
            return;
        }
        if (value < maximum) {
            buffer[position] = (char)(value + 1);
            return;
        }
        buffer[position] = '0';
    }
    buffer[2] = '1';
    ++*exponent;
}

static int make_hex(char *buffer, size_t capacity, long double value, int precision, int alternate, int uppercase, size_t *length, int *exponent_output) {
    long double mantissa = value;
    int exponent = 0;
    *length = 0;
    buffer[0] = 0;
    if (value == 0.0L) {
        if (append_char(buffer, capacity, length, '0') != 0 || append_char(buffer, capacity, length, uppercase ? 'X' : 'x') != 0 || append_char(buffer, capacity, length, '0') != 0) return -1;
        if (precision || alternate) if (append_char(buffer, capacity, length, '.') != 0) return -1;
        for (int i = 0; i < precision; ++i) if (append_char(buffer, capacity, length, '0') != 0) return -1;
        *exponent_output = 0;
        return 0;
    }
    while (mantissa >= 2.0L) { mantissa /= 2.0L; ++exponent; }
    while (mantissa < 1.0L) { mantissa *= 2.0L; --exponent; }
    if (append_char(buffer, capacity, length, '0') != 0 || append_char(buffer, capacity, length, uppercase ? 'X' : 'x') != 0 || append_char(buffer, capacity, length, '1') != 0) return -1;
    mantissa -= 1.0L;
    if (precision || alternate) if (append_char(buffer, capacity, length, '.') != 0) return -1;
    for (int i = 0; i < precision; ++i) {
        mantissa *= 16.0L;
        int digit = (int)mantissa;
        if (digit < 0) digit = 0;
        if (digit > 15) digit = 15;
        char value_char = (char)(digit < 10 ? '0' + digit : (uppercase ? 'A' : 'a') + digit - 10);
        if (append_char(buffer, capacity, length, value_char) != 0) return -1;
        mantissa -= digit;
    }
    mantissa *= 16.0L;
    round_hex(buffer, length, (int)mantissa, uppercase, &exponent);
    *exponent_output = exponent;
    return 0;
}

static int append_exponent(char *buffer, size_t capacity, size_t *length, char marker, int exponent, int minimum_digits) {
    char digits[32];
    unsigned value = (unsigned)(exponent < 0 ? -exponent : exponent);
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    if (append_char(buffer, capacity, length, marker) != 0 || append_char(buffer, capacity, length, exponent < 0 ? '-' : '+') != 0) return -1;
    for (int i = (int)count; i < minimum_digits; ++i) {
        if (append_char(buffer, capacity, length, '0') != 0) return -1;
    }
    while (count) if (append_char(buffer, capacity, length, digits[--count]) != 0) return -1;
    return 0;
}

size_t orion_format_float(char *output, size_t capacity, long double value, char conversion, int precision, int alternate, int long_double_value, int *negative) {
    char buffer[FLOAT_TEXT_CAPACITY];
    size_t length = 0;
    int uppercase = conversion == 'F' || conversion == 'E' || conversion == 'G' || conversion == 'A';
    *negative = __builtin_signbitl(value) != 0;
    if (*negative) value = -value;
    if (value != value || (value != 0.0L && value * 0.5L == value)) {
        const char *word = value != value ? (uppercase ? "NAN" : "nan") : (uppercase ? "INF" : "inf");
        length = 3;
        memcpy(buffer, word, length);
        buffer[length] = 0;
    } else {
        if (precision < 0) precision = conversion == 'a' || conversion == 'A' ? (long_double_value ? 16 : 13) : 6;
        if (precision > 2048) return (size_t)-1;
        if (conversion == 'f' || conversion == 'F') {
            if (make_fixed(buffer, sizeof(buffer), value, precision, alternate, &length) != 0) return (size_t)-1;
        } else if (conversion == 'e' || conversion == 'E') {
            int exponent;
            if (make_scientific(buffer, sizeof(buffer), value, precision, alternate, &length, &exponent) != 0 ||
                append_exponent(buffer, sizeof(buffer), &length, uppercase ? 'E' : 'e', exponent, 2) != 0) return (size_t)-1;
        } else if (conversion == 'g' || conversion == 'G') {
            int significant = precision ? precision : 1;
            long double mantissa;
            int exponent = normalize_decimal(value, &mantissa);
            if (exponent < -4 || exponent >= significant) {
                if (make_scientific(buffer, sizeof(buffer), value, significant - 1, alternate, &length, &exponent) != 0) return (size_t)-1;
                if (!alternate) trim_decimal(buffer, &length);
                if (append_exponent(buffer, sizeof(buffer), &length, uppercase ? 'E' : 'e', exponent, 2) != 0) return (size_t)-1;
            } else {
                int fractional = significant - exponent - 1;
                if (make_fixed(buffer, sizeof(buffer), value, fractional, alternate, &length) != 0) return (size_t)-1;
                if (!alternate) trim_decimal(buffer, &length);
            }
        } else if (conversion == 'a' || conversion == 'A') {
            int exponent;
            if (make_hex(buffer, sizeof(buffer), value, precision, alternate, uppercase, &length, &exponent) != 0 ||
                append_exponent(buffer, sizeof(buffer), &length, uppercase ? 'P' : 'p', exponent, 1) != 0) return (size_t)-1;
        } else {
            return (size_t)-1;
        }
    }
    if (capacity) {
        size_t copied = length < capacity - 1 ? length : capacity - 1;
        memcpy(output, buffer, copied);
        output[copied] = 0;
    }
    return length;
}
