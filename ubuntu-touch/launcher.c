// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

/* Starts XCSoar from a click package. This is not a shell script,
   because the AppArmor profile of Ubuntu Touch does not allow a shell. */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* the only folder for data which the AppArmor profile allows */
#define DATA_DIR ".local/share/xcsoar.jmlich"

/* XCSoar with SDL assumes 96 dpi, which gives tiny text on a phone.
   On the first start, write a profile with the "Display resolution"
   that matches the Lomiri grid unit (8 px = 96 dpi); the user can
   change it later in XCSoar. */
static void
WriteFirstProfile(const char *home)
{
  /* the choices of the "Display resolution" setting */
  static const unsigned dpi_choices[] = {
    120, 160, 240, 260, 280, 300, 340, 360, 400, 420, 520};

  const char *grid_unit = getenv("GRID_UNIT_PX");
  if (grid_unit == NULL || atoi(grid_unit) <= 0) return;

  const unsigned dpi = atoi(grid_unit) * 12;
  unsigned best      = dpi_choices[0];
  for (unsigned i = 0; i < sizeof(dpi_choices) / sizeof(dpi_choices[0]); ++i)
    if (abs((int)dpi_choices[i] - (int)dpi) < abs((int)best - (int)dpi))
      best = dpi_choices[i];

  /* XCSoar keeps its profiles in a subfolder of the data folder */
  char dir[PATH_MAX], profiles[PATH_MAX + 16], profile[PATH_MAX + 64];
  snprintf(dir, sizeof(dir), "%s/" DATA_DIR, home);
  snprintf(profiles, sizeof(profiles), "%s/profiles", dir);
  snprintf(profile, sizeof(profile), "%s/default.prf", profiles);
  if (access(profile, F_OK) == 0) return;

  if (mkdir(dir, 0700) < 0 && errno != EEXIST) return;
  if (mkdir(profiles, 0700) < 0 && errno != EEXIST) return;

  FILE *file = fopen(profile, "w");
  if (file == NULL) return;

  fprintf(file, "CustomDPI=\"%u\"\n", best);
  fclose(file);
}

int
main(int argc, char **argv)
{
  /* the package folder is the parent of bin/launcher */
  char appdir[PATH_MAX];
  const ssize_t length =
    readlink("/proc/self/exe", appdir, sizeof(appdir) - 1);
  const char *home = getenv("HOME");
  if (length < 0 || home == NULL) {
    fprintf(stderr, "Cannot find the package folder or HOME\n");
    return EXIT_FAILURE;
  }

  appdir[length] = '\0';
  for (int i = 0; i < 2; ++i) {
    char *slash = strrchr(appdir, '/');
    if (slash == NULL) return EXIT_FAILURE;
    *slash = '\0';
  }

  char program[PATH_MAX + 64], libraries[PATH_MAX + 64];
  char data_path[PATH_MAX + 64];
  snprintf(program, sizeof(program), "%s/bin/xcsoar", appdir);
  snprintf(libraries, sizeof(libraries), "%s/lib/" ARCH_TRIPLET, appdir);
  snprintf(data_path, sizeof(data_path), "-datapath=%s/" DATA_DIR, home);

  WriteFirstProfile(home);

  /* XCSoar looks for translations and fonts in $APPDIR/usr/share */
  setenv("APPDIR", appdir, 1);
  setenv("LD_LIBRARY_PATH", libraries, 1);
  setenv("SDL_VIDEODRIVER", "wayland", 0);

  char **args = calloc(argc + 2, sizeof(*args));
  if (args == NULL) return EXIT_FAILURE;

  args[0] = program;
  args[1] = data_path;
  for (int i = 1; i < argc; ++i)
    args[i + 1] = argv[i];

  execv(program, args);
  perror(program);
  return EXIT_FAILURE;
}
