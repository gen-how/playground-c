/* Build script.
 *
 * Each subfolder containing main.c is a target, at any depth.
 * (e.g. "./leetcode/01/main.c" -> "./build/leetcode/01.exe")
 * The "build" folder is the output folder, so it is never a target.
 * Every build generates build/compile_commands.json for all programs.
 *
 * Usage:
 *   ./nob                     build every program.
 *   ./nob hello-world [...]   build only the specified targets.
 *   ./nob leetcode            build all targets below a folder without main.c.
 *   ./nob --asan [...]        build with AddressSanitizer, as "<target>-asan".
 *
 * NOTE: `./nob` itself is rebuilt when `nob.c` or `nob.h` is newer than `./nob`
 * executable.
 */

// Makes the self-rebuild must use the same flags as the bootstrap commands
// above.
#if defined(_MSC_VER) && !defined(__clang__)
#define NOB_REBUILD_URSELF(binary_path, source_path) \
    "cl.exe", "/nologo", "/std:c11", "/utf-8", nob_temp_sprintf("/Fe:%s", (binary_path)), source_path
#elif defined(_WIN32) && defined(__clang__)
#define NOB_REBUILD_URSELF(binary_path, source_path) "clang", "-std=c11", "-o", binary_path, source_path
#elif defined(_WIN32) && defined(__GNUC__)
#define NOB_REBUILD_URSELF(binary_path, source_path) "gcc", "-std=c11", "-o", binary_path, source_path
#else
#define NOB_REBUILD_URSELF(binary_path, source_path) "cc", "-std=c11", "-o", binary_path, source_path
#endif

#define NOB_IMPLEMENTATION
#include "nob.h"

static void append_std_flags(Nob_Cmd *cmd)
{
#if defined(_MSC_VER) && !defined(__clang__)
    nob_cmd_append(cmd, "/I.", "/std:c11", "/utf-8", "/W4", "/WX", "/nologo", "/Z7", "/D_CRT_SECURE_NO_WARNINGS");
#else
    nob_cmd_append(cmd, "-I.", "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-g");
#endif
}

/* Makes the program stop and report the source line on an invalid memory access. */
static void append_asan_flags(Nob_Cmd *cmd)
{
#if defined(_MSC_VER) && !defined(__clang__)
    nob_cmd_append(cmd, "/fsanitize=address");
#else
    nob_cmd_append(cmd, "-fsanitize=address", "-fno-omit-frame-pointer");
#endif
}

#define BUILD_DIR "build"

/* Only the top-level output directory and its descendants are reserved. */
static bool is_build_path(const char *path)
{
    size_t len = strlen(BUILD_DIR);

    return strncmp(path, BUILD_DIR, len) == 0 && (path[len] == '\0' || path[len] == '/');
}

/* Normalize a project-relative path without consulting the file system. */
static const char *normalize_path(const char *arg)
{
    if (!*arg || *arg == '/' || *arg == '\\' || strchr(arg, ':')) {
        return NULL;
    }
    char *path = nob_temp_strdup(arg);
    char *out = path;

    while (*arg) {
        size_t len = strcspn(arg, "/\\");
        if (len == 2 && strncmp(arg, "..", 2) == 0) {
            // Found `../` or `..\\`.
            if (out == path) {
                // Out of project root.
                return NULL;
            }

            // Pop the last component and its separator, stopping at the project root.
            while (out != path && out[-1] != '/')
                out--;
            if (out != path)
                out--;

        } else if (len && !(len == 1 && *arg == '.')) {
            if (out != path)
                *out++ = '/';
            memcpy(out, arg, len);
            out += len;
        }
        arg += len;
        arg += strspn(arg, "/\\");
    }

    // A path such as "foo/.." resolves to the current directory.
    *out = '\0';
    return out == path ? "." : path;
}

static bool make_parent_dirs(char *path)
{
    for (char *p = path; *p; ++p) {
        if (*p != '/')
            continue;

        *p = '\0';
        bool ok = nob_mkdir_if_not_exists(path);
        *p = '/';
        if (!ok)
            return false;
    }

    return true;
}

static const char *program_command(Nob_Cmd *cmd, const char *dir, const char *output, bool asan)
{
    const char *source = nob_temp_sprintf("%s/main.c", dir);
    nob_cc(cmd);
    append_std_flags(cmd);
    if (asan) {
        append_asan_flags(cmd);
    }
    nob_cc_output(cmd, output);
    nob_cc_inputs(cmd, source);
    return source;
}

static char *program_output(const char *dir, bool asan)
{
    return nob_temp_sprintf(BUILD_DIR "/%s%s", dir, asan ? "-asan" : "");
}

static bool build_program(const char *dir, bool asan)
{
    char *output = program_output(dir, asan);
    if (!make_parent_dirs(output)) {
        return false;
    }

    Nob_Cmd cmd = {0};
    program_command(&cmd, dir, output, asan);
    bool ok = nob_cmd_run(&cmd);
    nob_cmd_free(cmd);

    return ok;
}

static void append_json_string(Nob_String_Builder *json, const char *s)
{
    nob_da_append(json, '"');
    for (; *s; ++s) {
        if ((unsigned char)*s < 0x20) {
            nob_sb_appendf(json, "\\u%04x", (unsigned int)*s);
        } else {
            if (*s == '"' || *s == '\\')
                nob_da_append(json, '\\');
            nob_da_append(json, *s);
        }
    }
    nob_da_append(json, '"');
}

static bool write_compile_commands(const Nob_File_Paths *programs, bool asan)
{
    if (!nob_mkdir_if_not_exists(BUILD_DIR))
        return false;

    const char *root = nob_get_current_dir_temp();
    if (!root)
        return false;

    Nob_String_Builder json = {0};
    Nob_Cmd cmd = {0};
    nob_sb_append_cstr(&json, "[");
    for (size_t i = 0; i < programs->count; ++i) {
        size_t mark = nob_temp_save();
        const char *dir = programs->items[i];
        cmd.count = 0;
        const char *source = program_command(&cmd, dir, program_output(dir, asan), asan);
        if (i)
            nob_da_append(&json, ',');
        nob_sb_append_cstr(&json, "\n  {\"directory\": ");
        append_json_string(&json, root);
        nob_sb_append_cstr(&json, ", \"file\": ");
        append_json_string(&json, source);
        nob_sb_append_cstr(&json, ", \"arguments\": [");
        for (size_t j = 0; j < cmd.count; ++j) {
            if (j)
                nob_sb_append_cstr(&json, ", ");
            append_json_string(&json, cmd.items[j]);
        }
        nob_sb_append_cstr(&json, "]}");
        nob_temp_rewind(mark);
    }
    nob_sb_append_cstr(&json, "\n]\n");
    bool ok = nob_write_entire_file(BUILD_DIR "/compile_commands.json", json.items, json.count);
    nob_cmd_free(cmd);
    nob_sb_free(json);
    return ok;
}

static int compare_names(const void *lhs, const void *rhs)
{
    const char *s1 = *(const char *const *)lhs;
    const char *s2 = *(const char *const *)rhs;
    return strcmp(s1, s2);
}

static bool has_main(const char *dir)
{
    size_t mark = nob_temp_save();
    const char *path = nob_temp_sprintf("%s/main.c", dir);
    bool found = nob_file_exists(path) && nob_get_file_type(path) == NOB_FILE_REGULAR;
    nob_temp_rewind(mark);
    return found;
}

static bool collect_program(Nob_Walk_Entry entry)
{
    if (entry.level == 0 || entry.type != NOB_FILE_DIRECTORY) {
        // Skips '.' and non-directories.
        return true;
    }

    const char *path = entry.path;
    if (path[0] == '.' && (path[1] == '/' || path[1] == '\\'))
        path += 2;
    if (*nob_path_name(path) == '.' || is_build_path(path)) {
        // Skips hidden directories and build directory.
        *entry.action = NOB_WALK_SKIP;
        return true;
    }

    if (has_main(path)) {
        Nob_File_Paths *programs = entry.data;
        const char *dir = normalize_path(path);
        if (!dir)
            return false;
        nob_da_append(programs, dir);
    }
    return true;
}

static bool find_programs(const char *root, Nob_File_Paths *programs)
{
    if (strcmp(root, ".") != 0 && has_main(root)) {
        nob_da_append(programs, root);
        return true;
    }

    size_t start = programs->count;
    if (!nob_walk_dir(root, collect_program, .data = programs))
        return false;

    size_t count = programs->count - start;
    if (count == 0 && strcmp(root, ".") != 0) {
        nob_log(NOB_ERROR, "No main.c found under %s", root);
        return false;
    }

    if (count > 1) {
        qsort(programs->items + start, count, sizeof(*programs->items), compare_names);
    }
    return true;
}

int main(int argc, char **argv)
{
    NOB_GO_REBUILD_URSELF_PLUS(argc, argv, "nob.h");
    nob_shift(argv, argc); /* program name */

    bool asan = false;
    Nob_File_Paths programs = {0};
    while (argc > 0) {
        const char *arg = nob_shift(argv, argc);
        if (strcmp(arg, "--asan") == 0) {
            asan = true;
            continue;
        }

        const char *dir = normalize_path(arg);
        if (!dir || is_build_path(dir)) {
            nob_log(NOB_ERROR, "Invalid target path: %s", arg);
            return 1;
        }

        if (!find_programs(dir, &programs))
            return 1;
    }

    // Keep clangd aware of all programs even when building a single target.
    Nob_File_Paths all = {0};
    if (!find_programs(".", &all) || !write_compile_commands(&all, asan))
        return 1;

    if (programs.count == 0) {
        programs = all;
        if (programs.count == 0) {
            nob_log(NOB_WARNING, "No <folder>/main.c found");
            return 0;
        }
    } else {
        nob_da_free(all);
    }

    size_t failed = 0;
    nob_da_foreach(const char *, dir, &programs)
    {
        size_t mark = nob_temp_save();
        if (!build_program(*dir, asan)) {
            failed += 1;
        }
        nob_temp_rewind(mark);
    }

    if (failed > 0) {
        nob_log(NOB_ERROR, "%zu of %zu program(s) failed to build", failed, programs.count);
    }
    nob_da_free(programs);
    return failed > 0 ? 1 : 0;
}
