#pragma once

#ifdef FLUID_SCHEDULING
#define FLUID_LOOP_SCHEDULE schedule(runtime)
#else
#define FLUID_LOOP_SCHEDULE schedule(static)
#endif
