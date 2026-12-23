#include "occ_project_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; \
} } while (0)

static int write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    size_t length;
    int ok;
    if (!file) return 0;
    length = strlen(text);
    ok = fwrite(text, 1u, length, file) == length;
    if (fclose(file) != 0) ok = 0;
    return ok;
}

int main(int argc, char** argv) {
    OccProjectConfig config;
    char malformed_path[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];
    char invalid_format_path[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];
    char invalid_target_path[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];
    char duplicate_path[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];
    char missing_path[OCC_PROJECT_CONFIG_MAX_PATH_BYTES];
    const char* valid =
        "[project]\n"
        "schema = 1\n"
        "name = \"sample\"\n"
        "version = \"1.2.0\"\n"
        "edition = \"2026\"\n"
        "[include]\n"
        "path = \"include\"\n"
        "path = \"../shared libraries\"\n"
        "[dependencies]\n"
        "package = \"math@^1.0\"\n"
        "package = \"text@>=2.1,<3.0\"\n"
        "[build]\n"
        "target = \"Linux64\"\n"
        "optimization = \"o3\"\n"
        "stop_after_verify = true\n"
        "[output]\n"
        "kind = \"application\"\n"
        "format = \"auto\"\n"
        "file = \"bin/sample\"\n";

    CHECK(argc == 2);
    memset(&config, 0, sizeof(config));
    CHECK(write_text(argv[1], valid));
    CHECK(occ_project_config_load(argv[1], &config) == OCC_PROJECT_CONFIG_OK);
    CHECK(config.project_root != NULL);
    CHECK(strcmp(config.name, "sample") == 0);
    CHECK(strcmp(config.version, "1.2.0") == 0);
    CHECK(strcmp(config.language, "nexus-flow") == 0);
    CHECK(config.include_count == 2u);
    CHECK(strcmp(config.include_paths[0], "include") == 0);
    CHECK(strcmp(config.include_paths[1], "../shared libraries") == 0);
    CHECK(config.dependency_count == 2u);
    CHECK(strcmp(config.dependencies[0], "math@^1.0") == 0);
    CHECK(strcmp(config.target, "Linux64") == 0);
    CHECK(strcmp(config.optimization, "o3") == 0);
    CHECK(config.stop_after_verify == 1u);
    CHECK((config.present_fields & OCC_PROJECT_CONFIG_PRESENT_TARGET) != 0u);
    CHECK((config.present_fields & OCC_PROJECT_CONFIG_PRESENT_OPTIMIZATION) != 0u);
    CHECK((config.present_fields & OCC_PROJECT_CONFIG_PRESENT_STOP_AFTER_VERIFY) != 0u);
    CHECK(strcmp(config.output_format, "auto") == 0);
    CHECK(strcmp(config.output_file, "bin/sample") == 0);
    occ_project_config_destroy(&config);

    CHECK(snprintf(malformed_path, sizeof(malformed_path),
        "%s.malformed", argv[1]) > 0);
    CHECK(write_text(malformed_path, "[project]\nschema = 1\nname = \"unterminated\n"));
    CHECK(occ_project_config_load(malformed_path, &config) ==
        OCC_PROJECT_CONFIG_SYNTAX_ERROR);
    CHECK(config.project_root == NULL && config.include_count == 0u);
    (void)remove(malformed_path);

    CHECK(snprintf(invalid_format_path, sizeof(invalid_format_path),
        "%s.invalid-format", argv[1]) > 0);
    CHECK(write_text(invalid_format_path,
        "[project]\nschema = 1\nname = \"sample\"\n"
        "[output]\nkind = \"application\"\nformat = \"NX64\"\n"
        "file = \"sample.nx64\"\n"));
    CHECK(occ_project_config_load(invalid_format_path, &config) ==
        OCC_PROJECT_CONFIG_INVALID_VALUE);
    CHECK(config.project_root == NULL);
    (void)remove(invalid_format_path);

    CHECK(snprintf(invalid_target_path, sizeof(invalid_target_path),
        "%s.invalid-target", argv[1]) > 0);
    CHECK(write_text(invalid_target_path,
        "[project]\\nschema = 1\\nname = \\"sample\\"\\n"
        "[build]\\ntarget = \\"../outside\\"\\n"
        "[output]\\nkind = \\"application\\"\\nformat = \\"auto\\"\\n"
        "file = \\"sample\\"\\n"));
    CHECK(occ_project_config_load(invalid_target_path, &config) ==
        OCC_PROJECT_CONFIG_INVALID_VALUE);
    CHECK(config.project_root == NULL);
    (void)remove(invalid_target_path);

    CHECK(snprintf(duplicate_path, sizeof(duplicate_path),
        "%s.duplicate", argv[1]) > 0);
    CHECK(write_text(duplicate_path,
        "[project]\nschema = 1\nname = \"a\"\nname = \"b\"\n"));
    CHECK(occ_project_config_load(duplicate_path, &config) ==
        OCC_PROJECT_CONFIG_INVALID_VALUE);
    CHECK(config.project_root == NULL);
    (void)remove(duplicate_path);

    CHECK(snprintf(missing_path, sizeof(missing_path),
        "%s.missing", argv[1]) > 0);
    CHECK(occ_project_config_load(missing_path, &config) ==
        OCC_PROJECT_CONFIG_IO_ERROR);
    CHECK(config.project_root == NULL && config.include_count == 0u);

    (void)remove(argv[1]);
    puts("OCC project config schema 1 parsing tests registered (not executed).");
    return 0;
}
