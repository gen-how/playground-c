/* Build script.
 *
 * Every top-level folder that contains a `main.c` is one target.
 * (e.g. "./hello-world/main.c"  ->  "./build/hello-world.exe")
 * The "build" folder is the output folder, so it is never a target.
 *
 * Usage:
 *   ./nob                     build every program.
 *   ./nob hello-world [...]   build only the specified targets.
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
    nob_cmd_append(cmd, "/std:c11", "/utf-8", "/W4", "/WX", "/nologo", "/Z7", "/D_CRT_SECURE_NO_WARNINGS");
#else
    nob_cmd_append(cmd, "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-g");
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

/* If <dir>/main.c exists, <dir> is a folder, so no separate type check. */
static inline bool is_program(const char *dir)
{
    return strcmp(dir, BUILD_DIR) != 0 && nob_file_exists(nob_temp_sprintf("%s/main.c", dir));
}

/* True if `dir` starts with "..", which would put the output outside BUILD_DIR. */
static bool is_parent_path(const char *dir)
{
    return dir[0] == '.' && dir[1] == '.' && (dir[2] == '\0' || dir[2] == '/' || dir[2] == '\\');
}

static bool build_program(const char *dir, bool asan)
{
    if (!nob_mkdir_if_not_exists(BUILD_DIR)) {
        return false;
    }

    Nob_Cmd cmd = {0};
    nob_cc(&cmd);
    append_std_flags(&cmd);
    if (asan) {
        append_asan_flags(&cmd);
    }
    // A separate name keeps the normal build and its .obj file intact.
    nob_cc_output(&cmd, nob_temp_sprintf(BUILD_DIR "/%s%s", dir, asan ? "-asan" : ""));
    nob_cc_inputs(&cmd, nob_temp_sprintf("%s/main.c", dir));
    bool ok = nob_cmd_run(&cmd);
    nob_cmd_free(cmd);

    return ok;
}

static int compare_names(const void *lhs, const void *rhs)
{
    const char *s1 = *(const char *const *)lhs;
    const char *s2 = *(const char *const *)rhs;
    return strcmp(s1, s2);
}

/* Fills `programs` with every top-level folder that has a main.c, sorted by
 * name so the build order does not depend on the file system.
 */
static bool find_all_programs(Nob_File_Paths *programs)
{
    Nob_File_Paths entries = {0};
    if (!nob_read_entire_dir(".", &entries)) {
        return false;
    }
    nob_da_foreach(const char *, name, &entries)
    {
        // Skip ".", "..", and hidden folders such as ".git" and ".vscode".
        if ((*name)[0] != '.' && is_program(*name)) {
            nob_da_append(programs, *name);
        }
    }
    nob_da_free(entries);
    qsort(programs->items, programs->count, sizeof(*programs->items), compare_names);
    return true;
}

/* Strips trailing path separators, so shell completion ("hello-world/")
 * gives the same paths as "hello-world".
 */
static const char *trim_trailing_separators(const char *arg)
{
    size_t len = strlen(arg);
    while (len > 1 && (arg[len - 1] == '/' || arg[len - 1] == '\\')) {
        len -= 1;
    }
    return nob_temp_sprintf("%.*s", (int)len, arg);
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
        const char *dir = trim_trailing_separators(arg);
        if (is_parent_path(dir)) {
            nob_log(NOB_ERROR, "%s is outside this folder: paths starting with \"..\" are not allowed", dir);
            return 1;
        }
        if (!is_program(dir)) {
            nob_log(NOB_ERROR, "%s is not a program: %s/main.c not found", dir, dir);
            return 1;
        }
        nob_da_append(&programs, dir);
    }

    // No target given: build every program.
    if (programs.count == 0) {
        if (!find_all_programs(&programs)) {
            return 1;
        }
        if (programs.count == 0) {
            nob_log(NOB_WARNING, "No <folder>/main.c found");
            return 0;
        }
    }

    size_t failed = 0;
    nob_da_foreach(const char *, dir, &programs)
    {
        if (!build_program(*dir, asan)) {
            failed += 1;
        }
    }

    if (failed > 0) {
        nob_log(NOB_ERROR, "%zu of %zu program(s) failed to build", failed, programs.count);
    }
    nob_da_free(programs);
    return failed > 0 ? 1 : 0;
}
