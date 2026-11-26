int main(int argc, char **argv) {
    int lines_to_show = 10;
    int index = 1;
    if (index < argc && !strcmp(argv[index], "-n")) {
        if (index + 1 >= argc) {
            util_write_text(2, "usage: tail [-n count] [file]\n");
            return 2;
        }
        lines_to_show = util_parse_number(argv[index + 1]);
        index += 2;
    } else if (index < argc && argv[index][0] == '-' && argv[index][1] >= '0' && argv[index][1] <= '9') {
        lines_to_show = util_parse_number(argv[index] + 1);
        ++index;
    }
    if (lines_to_show < 0 || argc - index > 1) {
        util_write_text(2, "tail: invalid line count or file count\n");
        return 2;
    }
    int descriptor = 0;
    int close_descriptor = 0;
    if (index < argc) {
        descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "tail: cannot open file\n");
            return 1;
        }
        close_descriptor = 1;
    }
    char buffer[512];
    ssize_t count;
    int total_lines = 0;
    int total_bytes = 0;
    char last = 0;
    while ((count = read(descriptor, buffer, 512)) > 0) {
        total_bytes += (int)count;
        for (int i = 0; i < count; ++i) {
            last = buffer[i];
            if (last == '\n') ++total_lines;
        }
    }
    if (count < 0) {
        if (close_descriptor) close(descriptor);
        util_write_text(2, "tail: read failed\n");
        return 1;
    }
    if (total_bytes && last != '\n') ++total_lines;
    int skip_lines = total_lines - lines_to_show;
    if (skip_lines < 0) skip_lines = 0;
    if (lseek(descriptor, 0, 0) < 0) {
        if (close_descriptor) close(descriptor);
        util_write_text(2, "tail: input cannot be repositioned\n");
        return 1;
    }
    int current_line = 0;
    int printing = skip_lines == 0;
    while ((count = read(descriptor, buffer, 512)) > 0) {
        int start = 0;
        for (int i = 0; i < count; ++i) {
            if (!printing && current_line >= skip_lines) {
                printing = 1;
                start = i;
            }
            if (buffer[i] == '\n') {
                ++current_line;
                if (!printing && current_line >= skip_lines) {
                    printing = 1;
                    start = i + 1;
                }
            }
        }
        if (printing && start < count) util_write_all(1, buffer + start, (size_t)(count - start));
    }
    if (count < 0) {
        if (close_descriptor) close(descriptor);
        return 1;
    }
    if (close_descriptor) close(descriptor);
    return 0;
}
