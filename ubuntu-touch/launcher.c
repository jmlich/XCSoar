// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

/* Starts XCSoar from a click package. This is not a shell script,
   because the AppArmor profile of Ubuntu Touch does not allow a shell. */

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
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

  /* 0: no grid unit, keep the XCSoar default */
  const char *grid_unit = getenv("GRID_UNIT_PX");
  const int dpi         = grid_unit != NULL ? atoi(grid_unit) * 12 : 0;
  unsigned best         = 0;
  if (dpi > 0) {
    best = dpi_choices[0];
    for (unsigned i = 0; i < sizeof(dpi_choices) / sizeof(dpi_choices[0]); ++i)
      if (abs((int)dpi_choices[i] - dpi) < abs((int)best - dpi))
        best = dpi_choices[i];
  }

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

  if (best > 0) fprintf(file, "CustomDPI=\"%u\"\n", best);
  fclose(file);
}

/* The default device A of XCSoar on Linux is a serial port, which a
   phone does not have.  In each profile that has no device A set up,
   make device A read the position of the phone from gps-helper.  A
   device A that the user set up stays as it is. */
static void
AddGPSDevice(const char *home)
{
  char profiles[PATH_MAX];
  snprintf(profiles, sizeof(profiles), "%s/" DATA_DIR "/profiles", home);

  DIR *dir = opendir(profiles);
  if (dir == NULL) return;

  struct dirent *entry;
  while ((entry = readdir(dir)) != NULL) {
    const size_t length = strlen(entry->d_name);
    if (length < 5 || strcmp(entry->d_name + length - 4, ".prf") != 0)
      continue;

    char path[PATH_MAX + 256];
    snprintf(path, sizeof(path), "%s/%s", profiles, entry->d_name);
    FILE *file = fopen(path, "r+");
    if (file == NULL) continue;

    char line[1024];
    int have_device = 0;
    while (fgets(line, sizeof(line), file) != NULL)
      if (strncmp(line, "PortType=", 9) == 0) have_device = 1;

    /* the empty line ends a last line without a newline; a write
       after a read needs a seek */
    if (!have_device && fseek(file, 0, SEEK_END) == 0)
      fprintf(file,
              "\nDeviceA=\"Generic\"\n"
              "PortType=\"tcp_client\"\n"
              "PortIPAddress=\"127.0.0.1\"\n"
              "PortTCPPort=\"10110\"\n");
    fclose(file);
  }
  closedir(dir);
}

/* Runs gps-helper next to XCSoar; it stops when XCSoar exits. */
static void
StartGPSHelper(const char *appdir)
{
  char helper[PATH_MAX + 64];
  snprintf(helper, sizeof(helper), "%s/bin/gps-helper", appdir);

  const pid_t parent = getpid();
  if (fork() != 0) return;

  prctl(PR_SET_PDEATHSIG, SIGTERM);
  if (getppid() != parent) _exit(EXIT_SUCCESS);

  execl(helper, helper, (char *)NULL);
  perror(helper);
  _exit(EXIT_FAILURE);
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
  AddGPSDevice(home);

  /* XCSoar looks for translations and fonts in $APPDIR/usr/share */
  setenv("APPDIR", appdir, 1);
  setenv("LD_LIBRARY_PATH", libraries, 1);
  setenv("SDL_VIDEODRIVER", "wayland", 0);

  StartGPSHelper(appdir);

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
