/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef __POSITION_INTERFACE__H__
#define __POSITION_INTERFACE__H__

#include <stdbool.h>

/* position configuration parameters name */
#define CONFIG_STRING_POSITION_X "x"
#define CONFIG_STRING_POSITION_Y "y"
#define CONFIG_STRING_POSITION_Z "z"

#define HELP_STRING_POSITION "Postion coordinates (x, y, z) config params"

// Position parameters config
/*----------------------------------------------------------------------------------------------------------------------------------------------------*/
/*                                            position configuration          parameters */
/*   optname                                         helpstr            paramflags    XXXptr              defXXXval type numelt */
/*----------------------------------------------------------------------------------------------------------------------------------------------------*/
// clang-format off
#define POSITION_CONFIG_PARAMS_DEF { \
  {CONFIG_STRING_POSITION_X,  HELP_STRING_POSITION, 0,        .dblptr=&(position->X),                 .defuintval=0,           TYPE_DOUBLE,     0},    \
  {CONFIG_STRING_POSITION_Y,  HELP_STRING_POSITION, 0,        .dblptr=&(position->Y),                 .defuintval=0,           TYPE_DOUBLE,     0},    \
  {CONFIG_STRING_POSITION_Z,  HELP_STRING_POSITION, 0,        .dblptr=&(position->Z),                 .defuintval=0,           TYPE_DOUBLE,     0},    \
  {"vx", "ECEF velocity along X in m/s",           0,        .dblptr=&motion->velocity.X,            .defdblval=0,           TYPE_DOUBLE,     0},    \
  {"vy", "ECEF velocity along Y in m/s",           0,        .dblptr=&motion->velocity.Y,            .defdblval=0,           TYPE_DOUBLE,     0},    \
  {"vz", "ECEF velocity along Z in m/s",           0,        .dblptr=&motion->velocity.Z,            .defdblval=0,           TYPE_DOUBLE,     0},    \
  {"time", "Radio time of the position in seconds", 0,       .dblptr=&motion->time,                  .defdblval=0,           TYPE_DOUBLE,     0},    \
  {"circular", "Use a circular UE trajectory", PARAMFLAG_BOOL, .iptr=&circular,                     .defintval=0,           TYPE_INT,        0}     \
}
// clang-format on

typedef struct position {
  double X;
  double Y;
  double Z;
} position_t;

typedef struct {
  position_t velocity;
  double time;
  double omega; // rad/s, zero for linear motion
} ue_motion_t;

bool get_position_coordinates(int Mod_id, position_t *position, ue_motion_t *motion);

#endif
