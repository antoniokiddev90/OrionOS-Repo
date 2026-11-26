static int parse_range_number(const char **cursor) {
    int value = 0;
    int digits = 0;
    while (**cursor >= '0' && **cursor <= '9') {
        value = value * 10 + (**cursor - '0');
        ++*cursor;
        digits = 1;
    }
    return digits ? value : -1;
}
static int field_selected(const char *specification, int field) {
    const char *cursor = specification;
    while (*cursor) {
        int first = parse_range_number(&cursor);
        int last = first;
        if (*cursor == '-') {
            ++cursor;
            last = parse_range_number(&cursor);
            if (last < 0) last = 2147483647;
        }
        if (first >= 0 && field >= first && field <= last) return 1;
        if (*cursor == ',') ++cursor;
        else if (*cursor) return 0;
    }
    return 0;
}
int main(int argc, char **argv) {
    char delimiter = '\t';
    const char *specification = 0;
    int index = 1;
    while (index < argc && argv[index][0] == '-') {
        if (!strcmp(argv[index], "-d")) {
            if (index + 1 >= argc || !argv[index + 1][0]) {
                util_write_text(2, "usage: cut -f fields [-d delimiter] [file]\n");
                return 2;
            }
            delimiter = argv[index + 1][0];
            index += 2;
        } else if (!strcmp(argv[index], "-f")) {
            if (index + 1 >= argc) {
                util_write_text(2, "usage: cut -f fields [-d delimiter] [file]\n");
                return 2;
            }
            specification = argv[index + 1];
            index += 2;
        } else {
            util_write_text(2, "cut: unsupported option\n");
            return 2;
        }
    }
    if (!specification || argc - index > 1) {
        util_write_text(2, "usage: cut -f fields [-d delimiter] [file]\n");
        return 2;
    }
    int descriptor = 0;
    int close_descriptor = 0;
    if (index < argc) {
        descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "cut: cannot open file\n");
            return 1;
        }
        close_descriptor = 1;
    }
    char line[1024];
    int length;
    int status = 0;
    while ((length = util_read_line(descriptor, line, 1024)) > 0) {
        int newline = length > 0 && line[length - 1] == '\n';
        int content_length = length - newline;
        int field = 1;
        int selected_before = 0;
        int start = 0;
        for (int i = 0; i <= content_length; ++i) {
            if (i == content_length || line[i] == delimiter) {
                if (field_selected(specification, field)) {
                    if (selected_before) util_write_all(1, &delimiter, 1);
                    if (i > start) util_write_all(1, line + start, (size_t)(i - start));
                    selected_before = 1;
                }
                ++field;
                start = i + 1;
            }
        }
        if (newline) util_write_text(1, "\n");
    }
    if (length < 0) status = 1;
    if (close_descriptor) close(descriptor);
    return status;
}
