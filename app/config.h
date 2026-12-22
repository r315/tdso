#ifndef _tdso_config_h_
#define _tdso_config_h_

/*
 * Compile-time feature configuration.
 * Override any of these with -D on the compiler command line.
 */

/* Draw sample timing and waves-per-second debug text over the grid */
#ifndef DSO_DEBUG_OVERLAY
#define DSO_DEBUG_OVERLAY 0
#endif

/* Compute and display Vpp and frequency measurements below the grid */
#ifndef DSO_ENABLE_MEASUREMENTS
#define DSO_ENABLE_MEASUREMENTS 1
#endif

/* Enable the power-on self-test mode (hold CENTER at boot) */
#ifndef DSO_ENABLE_TEST_MODE
#define DSO_ENABLE_TEST_MODE 1
#endif

#endif /* _tdso_config_h_ */
