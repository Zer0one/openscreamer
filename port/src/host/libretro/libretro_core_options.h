/*
 * libretro_core_options.h - the Libretro core: the Core Options, as a frontend is told them.
 *
 * libretro's standard core options template (version 2.0).  The definitions are OpenScreamer's;
 * the registration code below them is the template's, unchanged.  No translations yet, so
 * HAVE_NO_LANGEXTRA is set here and libretro_core_options_intl.h is not needed.
 *
 * THE RULES OF THE NAMES: keys begin with openscreamer_ and never change; labels are English in
 * Title Case; an option of every game comes first in its submenu, then those of some of the games,
 * named "<game>/<game>: <option>"; "(Restart)" ends the label of one that waits for a restart.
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
      "video",
      "Video",
      "Configure video options."
   },
   {
      "input",
      "Input",
      "Configure how the RetroPad drives the game."
   },
   { NULL, NULL, NULL },
};

struct retro_core_option_v2_definition option_defs_us[] = {
   {
      "openscreamer_resolution",
      "Video > Resolution (Restart)",
      "Resolution (Restart)",
      "The picture's size, as the original games have it: 320x200 or 640x400, both shown 4:3. Auto: 320x200 in Screamer and Screamer 2, 640x400 in Screamer Rally. 640x400 needs the game's high-resolution files. Applies on Restart.",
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
      "openscreamer_colors",
      "Video > Screamer 2/Screamer Rally: Colors (Restart)",
      "Screamer 2/Screamer Rally: Colors (Restart)",
      "The colors of the picture: 256, or the 65K-color graphics of the two games. Screamer has 256 only. Applies on Restart.",
      NULL,
      "video",
      {
         { "256", NULL },
         { "65k", "65K" },
         { NULL, NULL },
      },
      "256"
   },
   {
      "openscreamer_mirrored",
      "Video > Screamer/Screamer 2: Mirrored Picture",
      "Screamer/Screamer 2: Mirrored Picture",
      "Races with left and right exchanged, as Screamer's cheat does. Screamer Rally has none. Applies from the next race.",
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
      "Video > Screamer/Screamer 2: Upside-Down Picture",
      "Screamer/Screamer 2: Upside-Down Picture",
      "Races with the picture upside down, as Screamer's cheat does. Screamer Rally has none. Applies from the next race.",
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
      "openscreamer_rumble",
      "Input > Gamepad Rumble",
      "Gamepad Rumble",
      "The controller shakes with knocks, grass and skids, where the game and the controller can.",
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
      "openscreamer_version_screamer",
      "Screamer: Version (Restart)",
      NULL,
      "Which version of Screamer is played. The versions listed are those found where the content is: in archives of the game's versions (made with openscreamer-pack; a zip, or the folder it was unpacked into) and in folders of the game's files, each of which is one version. For a disc image the option only says which version it is. Auto: the version in the frontend's language if it was found, otherwise the first. Applies on Restart.",
      NULL,
      NULL,
      {
         { "auto", "Auto" },
         { "s1-europe", "Europe / Europe (Rerelease)" },
         { "s1-europe-rev1", "Europe (Rev 1)" },
         { "s1-italy", "Italy" },
         { "s1-usa", "USA" },
         { NULL, NULL },
      },
      "auto"
   },
   {
      "openscreamer_version_screamer2",
      "Screamer 2: Version (Restart)",
      NULL,
      "Which version of Screamer 2 is played. The versions listed are those found where the content is: in archives of the game's versions (made with openscreamer-pack; a zip, or the folder it was unpacked into) and in folders of the game's files, each of which is one version. For a disc image the option only says which version it is. Auto: the version in the frontend's language if it was found, otherwise the first. Applies on Restart.",
      NULL,
      NULL,
      {
         { "auto", "Auto" },
         { "s2-europe", "Europe" },
         { "s2-italy", "Italy" },
         { "s2-europe-rerelease", "Europe (Rerelease)" },
         { "s2-europe-soldout", "Europe (Sold Out Software)" },
         { "s2-poland", "Poland" },
         { "s2-usa", "USA" },
         { "s2-brazil", "Brazil (Covermount)" },
         { NULL, NULL },
      },
      "auto"
   },
   {
      "openscreamer_version_rally",
      "Screamer Rally: Version (Restart)",
      NULL,
      "Which version of Screamer Rally is played. The versions listed are those found where the content is: in archives of the game's versions (made with openscreamer-pack; a zip, or the folder it was unpacked into) and in folders of the game's files, each of which is one version. For a disc image the option only says which version it is. Auto: the version in the frontend's language if it was found, otherwise the first. Applies on Restart.",
      NULL,
      NULL,
      {
         { "auto", "Auto" },
         { "sr-europe", "Europe" },
         { "sr-italy", "Italy" },
         { NULL, NULL },
      },
      "auto"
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
