/*
 * libretro_core_options.h - the Libretro core: the Core Options, as a frontend is told them.
 *
 * libretro's standard core options template (version 2.0).  The definitions are OpenScreamer's;
 * the registration code below them is the template's, unchanged.  No translations yet, so
 * HAVE_NO_LANGEXTRA is set here and libretro_core_options_intl.h is not needed.
 *
 * THE RULES OF THE NAMES: keys begin with openscreamer_ and never change; labels are English in
 * Title Case; an option of every game comes first in its submenu, then those of some of the games,
 * named "<game>/<game>: <option>", in the order of the games; no option is ever hidden; "(Restart)"
 * ends the label of one that waits for a restart; what an option does is said in one line.
 * What each one does to the program is in options.c.
 */

#ifndef LIBRETRO_CORE_OPTIONS_H__
#define LIBRETRO_CORE_OPTIONS_H__

#include <stdlib.h>
#include <string.h>

#include "libretro.h"

#ifndef INLINE
#define INLINE inline
#endif

#ifndef HAVE_NO_LANGEXTRA
#define HAVE_NO_LANGEXTRA
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* RETRO_LANGUAGE_ENGLISH */

struct retro_core_option_v2_category option_cats_us[] = {
   {
      "system",
      "System",
      "Configure system options."
   },
   {
      "video",
      "Video",
      "Configure video options."
   },
   {
      "audio",
      "Audio",
      "Configure audio options."
   },
   {
      "input",
      "Input",
      "Configure input options."
   },
   { NULL, NULL, NULL },
};

struct retro_core_option_v2_definition option_defs_us[] = {
   {
      "openscreamer_network_fixes",
      "System > Network Game Fixes",
      "Network Game Fixes",
      "Fix faults of the original network game and lower its delay. The player who starts the game decides for all.",
      NULL,
      "system",
      {
         { "enabled",  "Enabled (Default)" },
         { "disabled", "Disabled (Original Game)" },
         { NULL, NULL },
      },
      "enabled"
   },
   {
      "openscreamer_version_screamer",
      "System > Screamer: Version (Restart)",
      "Screamer: Version (Restart)",
      "Select the version of the game, among those found.",
      NULL,
      "system",
      {
         { "s1-europe", "Europe (1995-10)" },
         { "s1-europe-rev1", "Europe (1995-11, Rev. 1)" },
         { "s1-europe-soldout", "Europe (1995-11, Rev. 1, Sold Out Software)" },
         { "s1-usa", "USA (1995-11)" },
         { "s1-italy", "Italy (1995-11)" },
         { NULL, NULL },
      },
      "s1-europe"
   },
   {
      "openscreamer_version_screamer2",
      "System > Screamer 2: Version (Restart)",
      "Screamer 2: Version (Restart)",
      "Select the version of the game, among those found.",
      NULL,
      "system",
      {
         { "s2-europe", "Europe (1996-10)" },
         { "s2-europe-rerelease", "Europe (1997-01)" },
         { "s2-europe-soldout", "Europe (1997-01, Sold Out Software)" },
         { "s2-usa", "USA (1997-01)" },
         { "s2-brazil", "Brazil (1997-01)" },
         { "s2-italy", "Italy (1996-10)" },
         { "s2-poland", "Poland (2001-11)" },
         { NULL, NULL },
      },
      "s2-europe"
   },
   {
      "openscreamer_version_rally",
      "System > Screamer Rally: Version (Restart)",
      "Screamer Rally: Version (Restart)",
      "Select the version of the game, among those found.",
      NULL,
      "system",
      {
         { "sr-europe", "Europe (1997-10)" },
         { "sr-italy", "Italy (1997-10)" },
         { NULL, NULL },
      },
      "sr-europe"
   },
   {
      "openscreamer_screamer_physics",
      "System > Screamer: Physics",
      "Screamer: Physics",
      "Select the pace of the race, as on a PC of the time. The frame rate stays the same.",
      NULL,
      "system",
      {
         { "30", "30Hz (Pentium 133)" },
         { "50", "50Hz (Pentium II)" },
         { NULL, NULL },
      },
      "30"
   },
   {
      "openscreamer_screamer2_physics",
      "System > Screamer 2: Physics",
      "Screamer 2: Physics",
      "Select the pace of the race, as on a PC of the time. '40Hz' may cause slow starts on some tracks.",
      NULL,
      "system",
      {
         { "20", "20Hz (Pentium 100)" },
         { "30", "30Hz (Pentium 166)" },
         { "40", "40Hz (Pentium 200)" },
         { NULL, NULL },
      },
      "30"
   },
   {
      "openscreamer_rally_physics",
      "System > Screamer Rally: Physics",
      "Screamer Rally: Physics",
      "Select the pace of the race, as on a PC of the time. A lower one gives the cars a higher top speed.",
      NULL,
      "system",
      {
         { "30", "30Hz (Pentium 166)" },
         { "40", "40Hz (Pentium MMX 233)" },
         { "50", "50Hz (Pentium II)" },
         { NULL, NULL },
      },
      "30"
   },
   {
      "openscreamer_damaged_car_fix",
      "System > Screamer 2 / Rally: Damaged Car Fix",
      "Screamer 2 / Rally: Damaged Car Fix",
      "Keep damaged cars from being thrown off the track for good. Takes effect from the next race.",
      NULL,
      "system",
      {
         { "enabled",  "Enabled (Default)" },
         { "disabled", "Disabled (Original Game)" },
         { NULL, NULL },
      },
      "enabled"
   },
   {
      "openscreamer_resolution",
      "Video > Resolution (Restart)",
      "Resolution (Restart)",
      "Select the software rendering resolution. 'Auto' uses 640x400 in Screamer Rally and 320x200 in the others.",
      NULL,
      "video",
      {
         { "auto",    "Auto" },
         { "320x200", NULL },
         { "640x400", NULL },
         { NULL, NULL },
      },
      "auto"
   },
   {
      "openscreamer_frame_rate",
      "Video > Frame Rate",
      "Frame Rate",
      "Select the frame rate. '60Hz' is smoother at the same speed.",
      NULL,
      "video",
      {
         { "30", "30Hz" },
         { "50", "50Hz" },
         { "60", "60Hz (Interpolated)" },
         { NULL, NULL },
      },
      "50"
   },
   {
      "openscreamer_detail",
      "Video > Detail",
      "Detail",
      "Select how much scenery is drawn, from the next race. 'Ultra+ (Aggressive)' shows more, but some buildings may look wrong.",
      NULL,
      "video",
      {
         { "low",        "Low" },
         { "mid",        "Mid" },
         { "high",       "High" },
         { "ultra",      "Ultra (Auto)" },
         { "ultra_plus", "Ultra+ (Aggressive)" },
         { NULL, NULL },
      },
      "ultra"
   },
   {
      "openscreamer_default_view",
      "Video > Default View",
      "Default View",
      "Select the view each race starts in. In Screamer Rally 'Cockpit' is the bonnet view; in Screamer 2 'Near' is.",
      NULL,
      "video",
      {
         { "last",    "Last Used (Original Game)" },
         { "road",    "Road" },
         { "cockpit", "Cockpit" },
         { "near",    "Near" },
         { "far",     "Far" },
         { NULL, NULL },
      },
      "last"
   },
   {
      "openscreamer_mirrored",
      "Video > Mirrored Picture",
      "Mirrored Picture",
      "Swap left and right in races. Takes effect from the next race.",
      NULL,
      "video",
      {
         { "disabled", NULL },
         { "enabled",  NULL },
         { NULL, NULL },
      },
      "disabled"
   },
   {
      "openscreamer_upside_down",
      "Video > Upside-Down Picture",
      "Upside-Down Picture",
      "Turn the picture upside down in races. Takes effect from the next race.",
      NULL,
      "video",
      {
         { "disabled", NULL },
         { "enabled",  NULL },
         { NULL, NULL },
      },
      "disabled"
   },
   {
      "openscreamer_colors",
      "Video > Screamer 2/Rally: Colors (Restart)",
      "Screamer 2/Rally: Colors (Restart)",
      "Select the number of colors in software rendering.",
      NULL,
      "video",
      {
         { "256", NULL },
         { "65k", "65K" },
         { NULL, NULL },
      },
      "65k"
   },
   {
      "openscreamer_render_mode",
      "Video > Screamer 2/Rally: Render Mode",
      "Screamer 2/Rally: Render Mode",
      "Select software rendering or the games' 3Dfx graphics (640x480, 65K colors). Takes effect when the content is loaded again.",
      NULL,
      "video",
      {
         { "software", "Software" },
         { "3dfx",     "3Dfx" },
         { NULL, NULL },
      },
#if OS_NATIVE_GLIDE
      "3dfx"
#else
      "software"
#endif
   },
   {
      "openscreamer_3dfx_backend",
      "Video > Screamer 2/Rally: 3Dfx Backend",
      "Screamer 2/Rally: 3Dfx Backend",
      "Draw 3Dfx on the graphics card (OpenGL, Vulkan) or on the CPU. Takes effect when the content is loaded again.",
      NULL,
      "video",
      {
         { "opengl", "OpenGL" },
#if OS_GPU_VULKAN
         { "vulkan", "Vulkan" },
#endif
         { "cpu",    "CPU" },
         { NULL, NULL },
      },
#if OS_GPU_VULKAN
      "vulkan"
#else
      "opengl"
#endif
   },
   {
      "openscreamer_3dfx_logo",
      "Video > Screamer 2/Rally: 3Dfx Logo (Restart)",
      "Screamer 2/Rally: 3Dfx Logo (Restart)",
      "Show the 3dfx logo at startup, if 'openscreamer/VOODOO.OVL' is present in RetroArch's system directory.",
      NULL,
      "video",
      {
         { "auto",     "Auto" },
         { "disabled", "Disabled" },
         { NULL, NULL },
      },
      "auto"
   },
   {
      "openscreamer_screamer_music",
      "Audio > Screamer: Music",
      "Screamer: Music",
      "Select CD audio tracks or FM music. 'Auto' uses OPL3 when the CD tracks are missing. AWE32 requires awe32.raw and Gravis UltraSound ultrasnd.zip in the system folder. Takes effect from the next song.",
      NULL,
      "audio",
      {
         { "auto", "Auto" },
         { "cd",   "CD" },
         { "opl2", "OPL2 (FM)" },
         { "opl3", "OPL3 (FM)" },
         { "awe32", "AWE32 (FM)" },
         { "gravis", "Gravis UltraSound (FM)" },
         { NULL, NULL },
      },
      "auto"
   },
   {
      "openscreamer_cd_volume",
      "Audio > DOS Mixer: CD Volume",
      "DOS Mixer: CD Volume",
      "Change the volume of the CD music, on top of the game's own setting.",
      NULL,
      "audio",
      {
         { "0",    "0%" },
         { "25",   "25%" },
         { "50",   "50%" },
         { "60",   "60%" },
         { "70",   "70%" },
         { "80",   "80%" },
         { "90",   "90%" },
         { "100",  "100%" },
         { "110",  "110%" },
         { "120",  "120%" },
         { "130",  "130%" },
         { "140",  "140%" },
         { "150",  "150%" },
         { "175",  "175%" },
         { "200",  "200%" },
         { NULL, NULL },
      },
      "100"
   },
   {
      "openscreamer_effects_volume",
      "Audio > DOS Mixer: Effects Volume",
      "DOS Mixer: Effects Volume",
      "Change the volume of effects and voices, on top of the game's own setting.",
      NULL,
      "audio",
      {
         { "0",    "0%" },
         { "25",   "25%" },
         { "50",   "50%" },
         { "60",   "60%" },
         { "70",   "70%" },
         { "80",   "80%" },
         { "90",   "90%" },
         { "100",  "100%" },
         { "110",  "110%" },
         { "120",  "120%" },
         { "130",  "130%" },
         { "140",  "140%" },
         { "150",  "150%" },
         { "175",  "175%" },
         { "200",  "200%" },
         { NULL, NULL },
      },
      "100"
   },
   {
      "openscreamer_screamer_fm_volume",
      "Audio > DOS Mixer: FM Volume (Screamer Only)",
      "DOS Mixer: FM Volume (Screamer Only)",
      "Change the volume of the FM music, on top of the game's own setting.",
      NULL,
      "audio",
      {
         { "0",    "0%" },
         { "25",   "25%" },
         { "50",   "50%" },
         { "60",   "60%" },
         { "70",   "70%" },
         { "80",   "80%" },
         { "90",   "90%" },
         { "100",  "100%" },
         { "110",  "110%" },
         { "120",  "120%" },
         { "130",  "130%" },
         { "140",  "140%" },
         { "150",  "150%" },
         { "175",  "175%" },
         { "200",  "200%" },
         { NULL, NULL },
      },
      "100"
   },
   {
      "openscreamer_rumble",
      "Input > Gamepad Rumble",
      "Gamepad Rumble",
      "Vibrate the controller on knocks, grass and skids.",
      NULL,
      "input",
      {
         { "enabled",  NULL },
         { "disabled", NULL },
         { NULL, NULL },
      },
      "enabled"
   },
   {
      "openscreamer_rally_steering",
      "Input > Screamer Rally: Steering Sensitivity",
      "Screamer Rally: Steering Sensitivity",
      "Set how far the analog stick turns the wheels. Takes effect from the next race.",
      NULL,
      "input",
      {
         { "low",    "Low" },
         { "medium", "Medium" },
         { "high",   "High" },
         { NULL, NULL },
      },
      "medium"
   },
   {
      "openscreamer_rally_steering_p2",
      "Input > Screamer Rally: Steering Sensitivity (Player 2)",
      "Screamer Rally: Steering Sensitivity (Player 2)",
      "Set how far the analog stick turns the wheels. Takes effect from the next race.",
      NULL,
      "input",
      {
         { "low",    "Low" },
         { "medium", "Medium" },
         { "high",   "High" },
         { NULL, NULL },
      },
      "medium"
   },
   { NULL, NULL, NULL, NULL, NULL, NULL, {{0}}, NULL },
};

struct retro_core_options_v2 options_us = {
   option_cats_us,
   option_defs_us
};

/*
 ********************************
 * Functions
 ********************************
*/

/* Handles configuration/setting of core options.
 * Should be called as early as possible - ideally inside
 * retro_set_environment(), and no later than retro_load_game()
 * > We place the function body in the header to avoid the
 *   necessity of adding more .c files (i.e. want this to
 *   be as painless as possible for core devs)
 */

static INLINE void libretro_set_core_options(retro_environment_t environ_cb,
      bool *categories_supported)
{
   unsigned version  = 0;
#ifndef HAVE_NO_LANGEXTRA
   unsigned language = 0;
#endif

   if (!environ_cb || !categories_supported)
      return;

   *categories_supported = false;

   if (!environ_cb(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION, &version))
      version = 0;

   if (version >= 2)
   {
#ifndef HAVE_NO_LANGEXTRA
      struct retro_core_options_v2_intl core_options_intl;

      core_options_intl.us    = &options_us;
      core_options_intl.local = NULL;

      if (environ_cb(RETRO_ENVIRONMENT_GET_LANGUAGE, &language) &&
          (language < RETRO_LANGUAGE_LAST) && (language != RETRO_LANGUAGE_ENGLISH))
         core_options_intl.local = options_intl[language];

      *categories_supported = environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL,
            &core_options_intl);
#else
      *categories_supported = environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2,
            &options_us);
#endif
   }
   else
   {
      size_t i, j;
      size_t option_index              = 0;
      size_t num_options               = 0;
      struct retro_core_option_definition
            *option_v1_defs_us         = NULL;
#ifndef HAVE_NO_LANGEXTRA
      size_t num_options_intl          = 0;
      struct retro_core_option_v2_definition
            *option_defs_intl          = NULL;
      struct retro_core_option_definition
            *option_v1_defs_intl       = NULL;
      struct retro_core_options_intl
            core_options_v1_intl;
#endif
      struct retro_variable *variables = NULL;
      char **values_buf                = NULL;

      /* Determine total number of options */
      while (true)
      {
         if (option_defs_us[num_options].key)
            num_options++;
         else
            break;
      }

      if (version >= 1)
      {
         /* Allocate US array */
         option_v1_defs_us = (struct retro_core_option_definition *)
               calloc(num_options + 1, sizeof(struct retro_core_option_definition));

         /* Copy parameters from option_defs_us array */
         for (i = 0; i < num_options; i++)
         {
            struct retro_core_option_v2_definition *option_def_us = &option_defs_us[i];
            struct retro_core_option_value *option_values         = option_def_us->values;
            struct retro_core_option_definition *option_v1_def_us = &option_v1_defs_us[i];
            struct retro_core_option_value *option_v1_values      = option_v1_def_us->values;

            option_v1_def_us->key           = option_def_us->key;
            option_v1_def_us->desc          = option_def_us->desc;
            option_v1_def_us->info          = option_def_us->info;
            option_v1_def_us->default_value = option_def_us->default_value;

            /* Values must be copied individually... */
            while (option_values->value)
            {
               option_v1_values->value = option_values->value;
               option_v1_values->label = option_values->label;

               option_values++;
               option_v1_values++;
            }
         }

#ifndef HAVE_NO_LANGEXTRA
         if (environ_cb(RETRO_ENVIRONMENT_GET_LANGUAGE, &language) &&
             (language < RETRO_LANGUAGE_LAST) && (language != RETRO_LANGUAGE_ENGLISH) &&
             options_intl[language])
            option_defs_intl = options_intl[language]->definitions;

         if (option_defs_intl)
         {
            /* Determine number of intl options */
            while (true)
            {
               if (option_defs_intl[num_options_intl].key)
                  num_options_intl++;
               else
                  break;
            }

            /* Allocate intl array */
            option_v1_defs_intl = (struct retro_core_option_definition *)
                  calloc(num_options_intl + 1, sizeof(struct retro_core_option_definition));

            /* Copy parameters from option_defs_intl array */
            for (i = 0; i < num_options_intl; i++)
            {
               struct retro_core_option_v2_definition *option_def_intl = &option_defs_intl[i];
               struct retro_core_option_value *option_values           = option_def_intl->values;
               struct retro_core_option_definition *option_v1_def_intl = &option_v1_defs_intl[i];
               struct retro_core_option_value *option_v1_values        = option_v1_def_intl->values;

               option_v1_def_intl->key           = option_def_intl->key;
               option_v1_def_intl->desc          = option_def_intl->desc;
               option_v1_def_intl->info          = option_def_intl->info;
               option_v1_def_intl->default_value = option_def_intl->default_value;

               /* Values must be copied individually... */
               while (option_values->value)
               {
                  option_v1_values->value = option_values->value;
                  option_v1_values->label = option_values->label;

                  option_values++;
                  option_v1_values++;
               }
            }
         }

         core_options_v1_intl.us    = option_v1_defs_us;
         core_options_v1_intl.local = option_v1_defs_intl;

         environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL, &core_options_v1_intl);
#else
         environ_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS, option_v1_defs_us);
#endif
      }
      else
      {
         /* Allocate arrays */
         variables  = (struct retro_variable *)calloc(num_options + 1,
               sizeof(struct retro_variable));
         values_buf = (char **)calloc(num_options, sizeof(char *));

         if (!variables || !values_buf)
            goto error;

         /* Copy parameters from option_defs_us array */
         for (i = 0; i < num_options; i++)
         {
            const char *key                        = option_defs_us[i].key;
            const char *desc                       = option_defs_us[i].desc;
            const char *default_value              = option_defs_us[i].default_value;
            struct retro_core_option_value *values = option_defs_us[i].values;
            size_t buf_len                         = 3;
            size_t default_index                   = 0;

            values_buf[i] = NULL;

            if (desc)
            {
               size_t num_values = 0;

               /* Determine number of values */
               while (true)
               {
                  if (values[num_values].value)
                  {
                     /* Check if this is the default value */
                     if (default_value)
                        if (strcmp(values[num_values].value, default_value) == 0)
                           default_index = num_values;

                     buf_len += strlen(values[num_values].value);
                     num_values++;
                  }
                  else
                     break;
               }

               /* Build values string */
               if (num_values > 0)
               {
                  buf_len += num_values - 1;
                  buf_len += strlen(desc);

                  values_buf[i] = (char *)calloc(buf_len, sizeof(char));
                  if (!values_buf[i])
                     goto error;

                  strcpy(values_buf[i], desc);
                  strcat(values_buf[i], "; ");

                  /* Default value goes first */
                  strcat(values_buf[i], values[default_index].value);

                  /* Add remaining values */
                  for (j = 0; j < num_values; j++)
                  {
                     if (j != default_index)
                     {
                        strcat(values_buf[i], "|");
                        strcat(values_buf[i], values[j].value);
                     }
                  }
               }
            }

            variables[option_index].key   = key;
            variables[option_index].value = values_buf[i];
            option_index++;
         }

         /* Set variables */
         environ_cb(RETRO_ENVIRONMENT_SET_VARIABLES, variables);
      }

error:
      /* Clean up */

      if (option_v1_defs_us)
      {
         free(option_v1_defs_us);
         option_v1_defs_us = NULL;
      }

#ifndef HAVE_NO_LANGEXTRA
      if (option_v1_defs_intl)
      {
         free(option_v1_defs_intl);
         option_v1_defs_intl = NULL;
      }
#endif

      if (values_buf)
      {
         for (i = 0; i < num_options; i++)
         {
            if (values_buf[i])
            {
               free(values_buf[i]);
               values_buf[i] = NULL;
            }
         }

         free(values_buf);
         values_buf = NULL;
      }

      if (variables)
      {
         free(variables);
         variables = NULL;
      }
   }
}

#ifdef __cplusplus
}
#endif

#endif
