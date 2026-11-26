static int find_match(const char *line, int start, int line_length, const char *pattern, int pattern_length) {
    if (pattern_length > line_length - start) return -1;
    for (int i = start; i + pattern_length <= line_length; ++i) {
        int j = 0;
        while (j < pattern_length && line[i + j] == pattern[j]) ++j;
        if (j == pattern_length) return i;
    }
    return -1;
}
static int substitute_line(const char *line, int line_length, const char *pattern, const char *replacement, int global, char *output, int capacity) {
    int pattern_length = (int)strlen(pattern);
    int replacement_length = (int)strlen(replacement);
    int input = 0;
    int used = 0;
    int changed = 0;
    if (!pattern_length) return -1;
    while (input < line_length) {
        int position = find_match(line, input, line_length, pattern, pattern_length);
        if (position < 0 || (changed && !global)) {
            while (input < line_length && used + 1 < capacity) output[used++] = line[input++];
            break;
        }
        while (input < position && used + 1 < capacity) output[used++] = line[input++];
        if (used + replacement_length >= capacity) return -1;
        for (int i = 0; i < replacement_length; ++i) output[used++] = replacement[i];
        input += pattern_length;
        changed = 1;
    }
    output[used] = 0;
    return changed;
}
int main(int argc, char **argv) {
    int silent = 0;
    int index = 1;
    if (index < argc && !strcmp(argv[index], "-n")) {
        silent = 1;
        ++index;
    }
    if (argc - index < 1 || argc - index > 2) {
        util_write_text(2, "usage: sed [-n] 's/pattern/replacement/[gp]' [file]\n");
        return 2;
    }
    const char *expression = argv[index++];
    if (expression[0] != 's' || !expression[1]) {
        util_write_text(2, "sed: only substitution expressions are supported\n");
        return 2;
    }
    char delimiter = expression[1];
    char pattern[128];
    char replacement[128];
    int used = 0;
    const char *cursor = expression + 2;
    while (*cursor && *cursor != delimiter && used < 127) pattern[used++] = *cursor++;
    if (*cursor != delimiter || used >= 127) {
        util_write_text(2, "sed: invalid substitution expression\n");
        return 2;
    }
    pattern[used] = 0;
    ++cursor;
    used = 0;
    while (*cursor && *cursor != delimiter && used < 127) replacement[used++] = *cursor++;
    if (*cursor != delimiter || used >= 127 || !pattern[0]) {
        util_write_text(2, "sed: invalid substitution expression\n");
        return 2;
    }
    replacement[used] = 0;
    ++cursor;
    int global = 0;
    int print_changed = 0;
    while (*cursor) {
        if (*cursor == 'g') global = 1;
        else if (*cursor == 'p') print_changed = 1;
        else {
            util_write_text(2, "sed: unsupported substitution flag\n");
            return 2;
        }
        ++cursor;
    }
    int descriptor = 0;
    int close_descriptor = 0;
    if (index < argc) {
        descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "sed: cannot open file\n");
            return 2;
        }
        close_descriptor = 1;
    }
    char line[1024];
    char output[2048];
    int length;
    int status = 0;
    while ((length = util_read_line(descriptor, line, 1024)) > 0) {
        int changed = substitute_line(line, length, pattern, replacement, global, output, 2048);
        if (changed < 0) {
            util_write_text(2, "sed: line exceeds output capacity\n");
            status = 2;
            break;
        }
        if ((!silent && !print_changed) || changed) {
            const char *result = changed ? output : line;
            int result_length = (int)strlen(result);
            util_write_all(1, result, (size_t)result_length);
            if (!result_length || result[result_length - 1] != '\n') util_write_text(1, "\n");
        }
    }
    if (length < 0) status = 2;
    if (close_descriptor) close(descriptor);
    return status;
}
