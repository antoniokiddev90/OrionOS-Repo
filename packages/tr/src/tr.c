static int set_value(const char *set, int wanted) {
    int index = 0;
    int expanded = 0;
    while (set[index]) {
        int first = (unsigned char)set[index++];
        int last = first;
        if (set[index] == '-' && set[index + 1]) {
            last = (unsigned char)set[index + 1];
            index += 2;
        }
        if (first <= last) {
            for (int value = first; value <= last; ++value) {
                if (expanded == wanted) return value;
                ++expanded;
            }
        } else {
            for (int value = first; value >= last; --value) {
                if (expanded == wanted) return value;
                ++expanded;
            }
        }
    }
    return -1;
}
static int set_position(const char *set, int value) {
    for (int index = 0;; ++index) {
        int item = set_value(set, index);
        if (item < 0) return -1;
        if (item == (unsigned char)value) return index;
    }
}
static int set_length(const char *set) {
    int length = 0;
    while (set_value(set, length) >= 0) ++length;
    return length;
}
int main(int argc, char **argv) {
    int delete_mode = 0;
    int index = 1;
    if (index < argc && !strcmp(argv[index], "-d")) {
        delete_mode = 1;
        ++index;
    }
    if (argc - index != (delete_mode ? 1 : 2)) {
        util_write_text(2, "usage: tr [-d] set1 [set2]\n");
        return 2;
    }
    const char *source = argv[index++];
    const char *target = delete_mode ? "" : argv[index];
    int target_length = delete_mode ? 0 : set_length(target);
    if (!delete_mode && !target_length) {
        util_write_text(2, "tr: target set cannot be empty\n");
        return 2;
    }
    char buffer[512];
    ssize_t count;
    while ((count = read(0, buffer, 512)) > 0) {
        char output[512];
        int used = 0;
        for (int i = 0; i < count; ++i) {
            int position = set_position(source, buffer[i]);
            if (position < 0) output[used++] = buffer[i];
            else if (!delete_mode) {
                if (position >= target_length) position = target_length - 1;
                output[used++] = (char)set_value(target, position);
            }
        }
        if (used && util_write_all(1, output, (size_t)used) != 0) return 1;
    }
    return count < 0;
}
