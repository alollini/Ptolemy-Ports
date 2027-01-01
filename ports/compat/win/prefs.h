#include <string.h>
extern "C" const char *pp_setting(const char *name, const char *otherwise);
static inline bool PrefsFindBool(const char *name) { return !strcmp(pp_setting(name, "true"), "true"); }
