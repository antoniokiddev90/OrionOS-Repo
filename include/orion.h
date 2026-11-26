typedef unsigned long size_t;
typedef long ssize_t;
typedef long off_t;
int open(const char *path, int flags, int mode);
ssize_t read(int descriptor, void *buffer, size_t size);
ssize_t write(int descriptor, const void *buffer, size_t size);
int close(int descriptor);
off_t lseek(int descriptor, off_t offset, int whence);
size_t strlen(const char *text);
int strcmp(const char *left, const char *right);
int strncmp(const char *left, const char *right, size_t count);
char *strchr(const char *text, int value);
void *memcpy(void *destination, const void *source, size_t size);
void *memset(void *destination, int value, size_t size);
int atoi(const char *text);
static int util_write_all(int descriptor, const char *data, size_t length) {
    size_t sent = 0;
    while (sent < length) {
        ssize_t count = write(descriptor, data + sent, length - sent);
        if (count <= 0) return -1;
        sent += (size_t)count;
    }
    return 0;
}
static int util_write_text(int descriptor, const char *text) {
    return util_write_all(descriptor, text, strlen(text));
}
static int util_read_line(int descriptor, char *buffer, int capacity) {
    int used = 0;
    char value;
    for (;;) {
        ssize_t count = read(descriptor, &value, 1);
        if (count < 0) return -1;
        if (!count) {
            if (!used) return 0;
            break;
        }
        if (used + 1 < capacity) buffer[used++] = value;
        if (value == '\n') break;
        if (used + 1 >= capacity) {
            while (value != '\n') {
                count = read(descriptor, &value, 1);
                if (count <= 0 || value == '\n') break;
            }
            break;
        }
    }
    buffer[used] = 0;
    return used;
}
static int util_parse_number(const char *text) {
    int sign = 1;
    int value = 0;
    if (*text == '-') {
        sign = -1;
        ++text;
    } else if (*text == '+') ++text;
    if (!*text) return 0;
    while (*text >= '0' && *text <= '9') {
        value = value * 10 + (*text - '0');
        ++text;
    }
    return value * sign;
}
static int util_write_number(int descriptor, int value) {
    char digits[16];
    char output[16];
    int count = 0;
    int used = 0;
    unsigned int number;
    if (value < 0) {
        output[used++] = '-';
        number = (unsigned int)(-value);
    } else number = (unsigned int)value;
    do {
        digits[count++] = (char)('0' + number % 10);
        number /= 10;
    } while (number);
    while (count) output[used++] = digits[--count];
    return util_write_all(descriptor, output, (size_t)used);
}
static int util_lower(int value) {
    if (value >= 'A' && value <= 'Z') return value + ('a' - 'A');
    return value;
}
