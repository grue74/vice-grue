/*
 * sid-resources.c - SID resources.
 *
 * Written by
 *  Teemu Rantanen <tvr@cs.hut.fi>
 *  Ettore Perazzoli <ettore@comm2000.it>
 *  Andreas Boose <viceteam@t-online.de>
 *  Marco van den Heuvel <blackystardust68@yahoo.com>
 *
 * This file is part of VICE, the Versatile Commodore Emulator.
 * See README for copyright notice.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
 *  02111-1307  USA.
 *
 */

#include "vice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "catweaselmkiii.h"
#include "hardsid.h"
#include "lib.h"
#include "log.h"
#include "machine.h"
#ifdef HAVE_PARSID
#include "parsid.h"
#endif
#include "hardsidusb.h"
#ifdef HAVE_USBSID
#include "usbsid.h"
#endif
#include "resources.h"
#include "sid-resources.h"
#include "sid.h"
#if defined(HAVE_RESIDFP)
#include "residfp.h"
#endif
#include "sound.h"
#include "types.h"
#include "util.h"

/*#define DEBUG_SIDRES*/

#ifdef DEBUG_SIDRES
#define DBG(x)  log_printf x
#else
#define DBG(x)
#endif

/* Resource handling -- Added by Ettore 98-04-26.  */

/* FIXME: We need sanity checks!  And do we really need all of these
   `close_sound()' calls?  */

/* #define SID_ENGINE_MODEL_DEBUG */

#if defined(HAVE_FASTSID) || defined(HAVE_RESID) || defined(HAVE_RESID_DTV) || defined(HAVE_RESIDFP)
static int sid_filters_enabled;       /* app_resources.sidFilters */
#endif
static int sid_model;                 /* app_resources.sidModel */
static int sid_chip_model[SOUND_SIDS_MAX]; /* Sid2Model and up by chipno, [0] unused */
#if defined(HAVE_RESID) || defined(HAVE_RESIDFP)
static int sid_resid_sampling;
#endif
#if defined(HAVE_RESID)
static int sid_resid_passband;
static int sid_resid_gain;
static int sid_resid_filter_bias;
static int sid_resid_8580_passband;
static int sid_resid_8580_gain;
static int sid_resid_8580_filter_bias;
static int sid_resid_enable_raw_output;
#endif
#if defined(HAVE_RESIDFP)
static int sid_residfp_6581_old_caps;
static int sid_residfp_output_noise;
static int sid_residfp_6581_filter_curve;
static int sid_residfp_6581_filter_range;
static int sid_residfp_8580_filter_curve;
static int sid_residfp_combined_waveform_strength;
static int sid_residfp_filter_c1;
static int sid_residfp_filter_c2;
static int sid_residfp_6581_dac_ratio;
static int sid_residfp_6581_dac_slope;
static int sid_residfp_6581_vth_offset;
static int sid_residfp_6581_opamp_load;
static int sid_residfp_6581_leak;
static int sid_residfp_6581_env_leak;
static int sid_residfp_6581_snake;
static int sid_residfp_6581_voice_range;
static int sid_residfp_6581_voice_dc;
static int sid_residfp_6581_dac_saturation;
static int sid_residfp_6581_summer_shift;
static int sid_residfp_6581_summer_spread;
static int sid_residfp_6581_mixer_spread;
static int sid_residfp_6581_switch_dc;
static int sid_residfp_6581_volume_steps;
static int sid_residfp_6581_resonance_q;
static int sid_residfp_6581_wave_offset;
static int sid_residfp_6581_curve_knot[RESIDFP_6581_CURVE_KNOTS];
static int sid_residfp_resonance_strength;
static int sid_residfp_6581_opamp_gain;
static int sid_residfp_6581_output[3];    /* volume div, follower kR, body */
#endif
int sid_stereo = 0;
int checking_sid_stereo;
int sid_panning = 0;                /* SidPanning: use the pan of each SID */
int sid_pan[SOUND_SIDS_MAX];        /* SidPan, Sid2Pan, ...: -100 left .. 100 right */
unsigned int sid2_address_start;
unsigned int sid2_address_end;
unsigned int sid3_address_start;
unsigned int sid3_address_end;
unsigned int sid4_address_start;
unsigned int sid4_address_end;
unsigned int sid5_address_start;
unsigned int sid5_address_end;
unsigned int sid6_address_start;
unsigned int sid6_address_end;
unsigned int sid7_address_start;
unsigned int sid7_address_end;
unsigned int sid8_address_start;
unsigned int sid8_address_end;
unsigned int sid9_address_start;
unsigned int sid9_address_end;
unsigned int sid10_address_start;
unsigned int sid10_address_end;
static int sid_engine;
#ifdef HAVE_HARDSID
static int sid_hardsid_main;
static int sid_hardsid_right;
#endif
#ifdef HAVE_USBSID
static int sid_usbsid_readmode;
static int sid_usbsid_audiomode;
static int sid_usbsid_buffsize;
static int sid_usbsid_diffsize;
static char *sid_usbsid_boards = NULL;
#endif

static int set_sid_engine(int set_engine, void *param)
{
    int engine = set_engine;

    DBG(("set_sid_engine: %d\n", engine));

    if (engine == SID_ENGINE_DEFAULT) {
#if defined(HAVE_RESIDFP)
        engine = SID_ENGINE_RESIDFP;
#elif defined(HAVE_RESID)
        engine = SID_ENGINE_RESID;
#else
        engine = SID_ENGINE_FASTSID;
#endif
    }

    switch (engine) {
#ifdef HAVE_FASTSID
        case SID_ENGINE_FASTSID:
#endif
#ifdef HAVE_RESID
        case SID_ENGINE_RESID:
#endif
#ifdef HAVE_RESIDFP
        case SID_ENGINE_RESIDFP:
#endif
#ifdef HAVE_CATWEASELMKIII
        case SID_ENGINE_CATWEASELMKIII:
#endif
#ifdef HAVE_HARDSID
        case SID_ENGINE_HARDSID:
#endif
#ifdef HAVE_PARSID
#if !defined(WINDOWS_COMPILE) || (defined(WINDOWS_COMPILE) && defined(HAVE_LIBIEEE1284))
        case SID_ENGINE_PARSID:
#endif
#endif
#ifdef HAVE_USBSID
        case SID_ENGINE_USBSID:
#endif
#ifdef HAVE_HARDSIDUSB
        case SID_ENGINE_HARDSIDUSB:
#endif
            break;
        default:
            return -1;
    }

    if (sid_engine_set(engine) < 0) {
        return -1;
    }

    sid_engine = engine;

#ifdef SID_ENGINE_MODEL_DEBUG
    log_debug(LOG_DEFAULT, "SID engine set to %d", engine);
#endif
    sound_state_changed = 1;

    return 0;
}

#if defined(HAVE_FASTSID) || defined(HAVE_RESID) || defined(HAVE_RESID_DTV) || defined(HAVE_RESIDFP)
static int set_sid_filters_enabled(int val, void *param)
{
    sid_filters_enabled = val ? 1 : 0;

    sid_state_changed = 1;

    return 0;
}
#endif

#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV)
static int set_sid_resid_enable_raw_output(int val, void *param)
{
    sid_resid_enable_raw_output = val ? 1 : 0;

    sid_state_changed = 1;

    return 0;
}
#endif

static int set_sid_stereo(int val, void *param)
{
    if ((machine_class == VICE_MACHINE_C64DTV) ||
        (machine_class == VICE_MACHINE_VIC20) ||
        (machine_class == VICE_MACHINE_PLUS4) ||
        (machine_class == VICE_MACHINE_PET) ||
        (machine_class == VICE_MACHINE_CBM5x0) ||
        (machine_class == VICE_MACHINE_CBM6x0)) {
        sid_stereo = 0;
    } else {
        if (val != sid_stereo) {
            if (val < 0 || val > (SOUND_SIDS_MAX - 1)) {
                return -1;
            }
            sid_stereo = val;
            sound_state_changed = 1;
            machine_sid2_enable(val);
        }
    }
    return 0;
}

#define SET_SIDx_ADDRESS(sid_nr)                                        \
    int sid_set_sid##sid_nr##_address(int val, void *param)             \
    {                                                                   \
        unsigned int sid_adr;                                           \
                                                                        \
        sid_adr = (unsigned int)val;                                    \
                                                                        \
        if (machine_sid##sid_nr##_check_range(sid_adr) < 0) {           \
            return -1;                                                  \
        }                                                               \
                                                                        \
        sid##sid_nr##_address_start = sid_adr;                          \
        sid##sid_nr##_address_end = sid##sid_nr##_address_start + 0x20; \
        return 0;                                                       \
    }

SET_SIDx_ADDRESS(2)
SET_SIDx_ADDRESS(3)
SET_SIDx_ADDRESS(4)
SET_SIDx_ADDRESS(5)
SET_SIDx_ADDRESS(6)
SET_SIDx_ADDRESS(7)
SET_SIDx_ADDRESS(8)
SET_SIDx_ADDRESS(9)
SET_SIDx_ADDRESS(10)

static int set_sid_chip_model(int val, void *param)
{
    int chipno = vice_ptr_to_int(param);

    switch (val) {
        case SID_MODEL_SAME_AS_FIRST:
        case SID_MODEL_6581:
        case SID_MODEL_8580:
        case SID_MODEL_8580D:
            break;
        default:
            return -1;
    }

    sid_chip_model[chipno] = val;
    sid_state_changed = 1;
    return 0;
}

/** \brief  Get the model of a SID
 *
 * \param[in]  chipno  number of the SID, 0 for the first
 *
 * \return  the model of that SID: its SidNModel resource, or SidModel when
 *          that is SID_MODEL_SAME_AS_FIRST or chipno is 0
 */
int sid_get_chip_model(int chipno)
{
    if (chipno <= 0 || chipno >= SOUND_SIDS_MAX
        || sid_chip_model[chipno] == SID_MODEL_SAME_AS_FIRST) {
        return sid_model;
    }
    return sid_chip_model[chipno];
}

static int set_sid_model(int val, void *param)
{
    sid_model = val;

    if (sid_model == SID_MODEL_DEFAULT) {
        sid_model = SID_MODEL_6581;
#ifdef HAVE_RESID
        if (machine_class == VICE_MACHINE_C64DTV) {
            sid_model = SID_MODEL_DTVSID;
        } else
#endif
        if ((machine_class == VICE_MACHINE_C128) ||
            (machine_class == VICE_MACHINE_C64) ||
            (machine_class == VICE_MACHINE_C64SC) ||
            (machine_class == VICE_MACHINE_SCPU64)){
            sid_model = SID_MODEL_8580;
        }
    }

    switch (sid_model) {
        case SID_MODEL_6581:
        case SID_MODEL_8580:
        case SID_MODEL_8580D:
#ifdef HAVE_RESID
        case SID_MODEL_DTVSID:
#endif
            break;
        default:
            return -1;
    }

#ifdef SID_ENGINE_MODEL_DEBUG
    log_debug(LOG_DEFAULT, "SID model set to %d", sid_model);
#endif
    sid_state_changed = 1;
    return 0;
}

#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV) || defined(HAVE_RESIDFP)
static int set_sid_resid_sampling(int val, void *param)
{
    switch (val) {
        case SID_RESID_SAMPLING_FAST:
        case SID_RESID_SAMPLING_INTERPOLATION:
        case SID_RESID_SAMPLING_RESAMPLING:
        case SID_RESID_SAMPLING_FAST_RESAMPLING:
            break;
        default:
            return -1;
    }

    sid_resid_sampling = val;
    sid_state_changed = 1;
    return 0;
}
#endif
#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV)
static int set_sid_resid_passband(int i, void *param)
{
    if (i < RESID_6581_PASSBAND_MIN) {
        i = RESID_6581_PASSBAND_MIN;
    } else if (i > RESID_6581_PASSBAND_MAX) {
        i = RESID_6581_PASSBAND_MAX;
    }

    sid_resid_passband = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_resid_gain(int i, void *param)
{
    if (i < RESID_6581_FILTER_GAIN_MIN) {
        i = RESID_6581_FILTER_GAIN_MIN;
    } else if (i > RESID_6581_FILTER_GAIN_MAX) {
        i = RESID_6581_FILTER_GAIN_MAX;
    }

    sid_resid_gain = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_resid_filter_bias(int i, void *param)
{
    if (i < RESID_6581_FILTER_BIAS_MIN) {
        i = RESID_6581_FILTER_BIAS_MIN;
    } else if (i > RESID_6581_FILTER_BIAS_MAX) {
        i = RESID_6581_FILTER_BIAS_MAX;
    }

    sid_resid_filter_bias = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_resid_8580_passband(int i, void *param)
{
    if (i < RESID_8580_PASSBAND_MIN) {
        i = RESID_8580_PASSBAND_MIN;
    } else if (i > RESID_8580_PASSBAND_MAX) {
        i = RESID_8580_PASSBAND_MAX;
    }

    sid_resid_8580_passband = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_resid_8580_gain(int i, void *param)
{
    if (i < RESID_8580_FILTER_GAIN_MIN) {
        i = RESID_8580_FILTER_GAIN_MIN;
    } else if (i > RESID_8580_FILTER_GAIN_MAX) {
        i = RESID_8580_FILTER_GAIN_MAX;
    }

    sid_resid_8580_gain = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_resid_8580_filter_bias(int i, void *param)
{
    if (i < RESID_8580_FILTER_BIAS_MIN) {
        i = RESID_8580_FILTER_BIAS_MIN;
    } else if (i > RESID_8580_FILTER_BIAS_MAX) {
        i = RESID_8580_FILTER_BIAS_MAX;
    }

    sid_resid_8580_filter_bias = i;
    sid_state_changed = 1;
    return 0;
}

#endif

#if defined(HAVE_RESIDFP)

static int sid_residfp_8580_resonance;
static int sid_residfp_8580_switch_dc;
static int sid_residfp_8580_sample_level;

static int set_sid_residfp_8580_resonance(int i, void *param)
{
    if (i < RESIDFP_8580_RESONANCE_MIN) {
        i = RESIDFP_8580_RESONANCE_MIN;
    } else if (i > RESIDFP_8580_RESONANCE_MAX) {
        i = RESIDFP_8580_RESONANCE_MAX;
    }
    sid_residfp_8580_resonance = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_8580_switch_dc(int i, void *param)
{
    if (i < RESIDFP_8580_SWITCH_DC_MIN) {
        i = RESIDFP_8580_SWITCH_DC_MIN;
    } else if (i > RESIDFP_8580_SWITCH_DC_MAX) {
        i = RESIDFP_8580_SWITCH_DC_MAX;
    }
    sid_residfp_8580_switch_dc = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_8580_sample_level(int i, void *param)
{
    if (i < RESIDFP_8580_SAMPLE_LEVEL_MIN) {
        i = RESIDFP_8580_SAMPLE_LEVEL_MIN;
    } else if (i > RESIDFP_8580_SAMPLE_LEVEL_MAX) {
        i = RESIDFP_8580_SAMPLE_LEVEL_MAX;
    }
    sid_residfp_8580_sample_level = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_8580_filter_curve(int i, void *param)
{
    if (i < RESIDFP_8580_FILTER_CURVE_MIN) {
        i = RESIDFP_8580_FILTER_CURVE_MIN;
    } else if (i > RESIDFP_8580_FILTER_CURVE_MAX) {
        i = RESIDFP_8580_FILTER_CURVE_MAX;
    }

    sid_residfp_8580_filter_curve = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_6581_filter_curve(int i, void *param)
{
    if (i < RESIDFP_6581_FILTER_CURVE_MIN) {
        i = RESIDFP_6581_FILTER_CURVE_MIN;
    } else if (i > RESIDFP_6581_FILTER_CURVE_MAX) {
        i = RESIDFP_6581_FILTER_CURVE_MAX;
    }

    sid_residfp_6581_filter_curve = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_6581_filter_range(int i, void *param)
{
    if (i < RESIDFP_6581_FILTER_RANGE_MIN) {
        i = RESIDFP_6581_FILTER_RANGE_MIN;
    } else if (i > RESIDFP_6581_FILTER_RANGE_MAX) {
        i = RESIDFP_6581_FILTER_RANGE_MAX;
    }

    sid_residfp_6581_filter_range = i;
    sid_state_changed = 1;
    return 0;
}

static int set_sid_residfp_combined_waveform_strength(int i, void *param)
{
    if (i < RESIDFP_COMBINED_WAVEFORM_STRENGTH_MIN) {
        i = RESIDFP_COMBINED_WAVEFORM_STRENGTH_MIN;
    } else if (i > RESIDFP_COMBINED_WAVEFORM_STRENGTH_MAX) {
        i = RESIDFP_COMBINED_WAVEFORM_STRENGTH_MAX;
    }

    sid_residfp_combined_waveform_strength = i;
    sid_state_changed = 1;
    return 0;
}

/* C1/C2 filter capacitor deviation: applied live, no SID re-init */
static int set_sid_residfp_filter_cap(int val, void *param)
{
    if (val < RESIDFP_FILTER_CAP_MIN) {
        val = RESIDFP_FILTER_CAP_MIN;
    } else if (val > RESIDFP_FILTER_CAP_MAX) {
        val = RESIDFP_FILTER_CAP_MAX;
    }

    if (vice_ptr_to_int(param) == 1) {
        sid_residfp_filter_c1 = val;
    } else {
        sid_residfp_filter_c2 = val;
    }
    residfp_set_filter_caps(sid_residfp_filter_c1, sid_residfp_filter_c2);
    return 0;
}

/* 6581 cutoff DAC 2R/R ratio: applied live, no SID re-init */
static int set_sid_residfp_6581_dac_ratio(int val, void *param)
{
    if (val < RESIDFP_6581_DAC_RATIO_MIN) {
        val = RESIDFP_6581_DAC_RATIO_MIN;
    } else if (val > RESIDFP_6581_DAC_RATIO_MAX) {
        val = RESIDFP_6581_DAC_RATIO_MAX;
    }
    sid_residfp_6581_dac_ratio = val;
    residfp_set_dac_ratio(val);
    return 0;
}

/* 6581 cutoff DAC slope: live */
static int set_sid_residfp_6581_dac_slope(int val, void *param)
{
    if (val < RESIDFP_6581_DAC_SLOPE_MIN) {
        val = RESIDFP_6581_DAC_SLOPE_MIN;
    } else if (val > RESIDFP_6581_DAC_SLOPE_MAX) {
        val = RESIDFP_6581_DAC_SLOPE_MAX;
    }
    sid_residfp_6581_dac_slope = val;
    residfp_set_dac_slope(val);
    return 0;
}

/* 6581 op-amp output loading: live */
static int set_sid_residfp_6581_opamp_load(int val, void *param)
{
    if (val < RESIDFP_6581_OPAMP_LOAD_MIN) {
        val = RESIDFP_6581_OPAMP_LOAD_MIN;
    } else if (val > RESIDFP_6581_OPAMP_LOAD_MAX) {
        val = RESIDFP_6581_OPAMP_LOAD_MAX;
    }
    sid_residfp_6581_opamp_load = val;
    residfp_set_opamp_load(val);
    return 0;
}

/* 6581 oscillator leak and envelope DAC level 0: live */
static int set_sid_residfp_6581_leak(int val, void *param)
{
    if (val < RESIDFP_6581_LEAK_MIN) {
        val = RESIDFP_6581_LEAK_MIN;
    } else if (val > RESIDFP_6581_LEAK_MAX) {
        val = RESIDFP_6581_LEAK_MAX;
    }
    sid_residfp_6581_leak = val;
    residfp_set_leak(sid_residfp_6581_leak, sid_residfp_6581_env_leak);
    return 0;
}

static int set_sid_residfp_6581_env_leak(int val, void *param)
{
    if (val < RESIDFP_6581_ENV_LEAK_MIN) {
        val = RESIDFP_6581_ENV_LEAK_MIN;
    } else if (val > RESIDFP_6581_ENV_LEAK_MAX) {
        val = RESIDFP_6581_ENV_LEAK_MAX;
    }
    sid_residfp_6581_env_leak = val;
    residfp_set_leak(sid_residfp_6581_leak, sid_residfp_6581_env_leak);
    return 0;
}

/* 6581 threshold voltage offset (mV): live */
static int set_sid_residfp_6581_vth_offset(int val, void *param)
{
    if (val < RESIDFP_6581_VTH_OFFSET_MIN) {
        val = RESIDFP_6581_VTH_OFFSET_MIN;
    } else if (val > RESIDFP_6581_VTH_OFFSET_MAX) {
        val = RESIDFP_6581_VTH_OFFSET_MAX;
    }
    sid_residfp_6581_vth_offset = val;
    residfp_set_vth_offset(val);
    return 0;
}

/* 6581 voice range (voice swing at the filter summer / mixer): live */
static int set_sid_residfp_6581_voice_range(int val, void *param)
{
    if (val < RESIDFP_6581_VOICE_RANGE_MIN) {
        val = RESIDFP_6581_VOICE_RANGE_MIN;
    } else if (val > RESIDFP_6581_VOICE_RANGE_MAX) {
        val = RESIDFP_6581_VOICE_RANGE_MAX;
    }
    sid_residfp_6581_voice_range = val;
    residfp_set_voice_range(val);
    return 0;
}

/* 6581 voice DC offset (mV): live */
static int set_sid_residfp_6581_voice_dc(int val, void *param)
{
    if (val < RESIDFP_6581_VOICE_DC_MIN) {
        val = RESIDFP_6581_VOICE_DC_MIN;
    } else if (val > RESIDFP_6581_VOICE_DC_MAX) {
        val = RESIDFP_6581_VOICE_DC_MAX;
    }
    sid_residfp_6581_voice_dc = val;
    residfp_set_voice_dc(val);
    return 0;
}

/* 6581 filter summer op-amp shift (mV): live */
static int set_sid_residfp_6581_summer_shift(int val, void *param)
{
    if (val < RESIDFP_6581_SUMMER_SHIFT_MIN) {
        val = RESIDFP_6581_SUMMER_SHIFT_MIN;
    } else if (val > RESIDFP_6581_SUMMER_SHIFT_MAX) {
        val = RESIDFP_6581_SUMMER_SHIFT_MAX;
    }
    sid_residfp_6581_summer_shift = val;
    residfp_set_summer_shift(val);
    return 0;
}

/* 6581 waveform DAC saturation (0/1): live */
static int set_sid_residfp_6581_dac_saturation(int val, void *param)
{
    sid_residfp_6581_dac_saturation = val ? 1 : 0;
    residfp_set_dac_saturation(sid_residfp_6581_dac_saturation);
    return 0;
}

/* 6581 filter summer spread: live */
static int set_sid_residfp_6581_summer_spread(int val, void *param)
{
    if (val < RESIDFP_6581_SUMMER_SPREAD_MIN) {
        val = RESIDFP_6581_SUMMER_SPREAD_MIN;
    } else if (val > RESIDFP_6581_SUMMER_SPREAD_MAX) {
        val = RESIDFP_6581_SUMMER_SPREAD_MAX;
    }
    sid_residfp_6581_summer_spread = val;
    residfp_set_summer_spread(val);
    return 0;
}

/* 6581 audio mixer spread: live */
static int set_sid_residfp_6581_mixer_spread(int val, void *param)
{
    if (val < RESIDFP_6581_MIXER_SPREAD_MIN) {
        val = RESIDFP_6581_MIXER_SPREAD_MIN;
    } else if (val > RESIDFP_6581_MIXER_SPREAD_MAX) {
        val = RESIDFP_6581_MIXER_SPREAD_MAX;
    }
    sid_residfp_6581_mixer_spread = val;
    residfp_set_mixer_spread(val);
    return 0;
}

/* 6581 DC step per voice routed into the filter: live */
static int set_sid_residfp_6581_switch_dc(int val, void *param)
{
    if (val < RESIDFP_6581_SWITCH_DC_MIN) {
        val = RESIDFP_6581_SWITCH_DC_MIN;
    } else if (val > RESIDFP_6581_SWITCH_DC_MAX) {
        val = RESIDFP_6581_SWITCH_DC_MAX;
    }
    sid_residfp_6581_switch_dc = val;
    residfp_set_6581_switch_dc(val);
    return 0;
}

/* 6581 volume steps, measured or even: live */
static int set_sid_residfp_6581_volume_steps(int val, void *param)
{
    sid_residfp_6581_volume_steps = val ? 1 : 0;
    residfp_set_6581_volume_steps(sid_residfp_6581_volume_steps);
    return 0;
}

/* 6581 snake resistor W/L scale: applied live, no SID re-init */
static int set_sid_residfp_6581_snake(int val, void *param)
{
    if (val < RESIDFP_6581_SNAKE_MIN) {
        val = RESIDFP_6581_SNAKE_MIN;
    } else if (val > RESIDFP_6581_SNAKE_MAX) {
        val = RESIDFP_6581_SNAKE_MAX;
    }
    sid_residfp_6581_snake = val;
    residfp_set_snake_scale(val);
    return 0;
}

/* 6581 resonance Q scale: applied live, no SID re-init */
static int set_sid_residfp_6581_resonance_q(int val, void *param)
{
    if (val < RESIDFP_6581_RESONANCE_Q_MIN) {
        val = RESIDFP_6581_RESONANCE_Q_MIN;
    } else if (val > RESIDFP_6581_RESONANCE_Q_MAX) {
        val = RESIDFP_6581_RESONANCE_Q_MAX;
    }
    sid_residfp_6581_resonance_q = val;
    residfp_set_resonance_q(val);
    return 0;
}

/* 6581 waveform DAC zero level: applied live, no SID re-init */
static int set_sid_residfp_6581_wave_offset(int val, void *param)
{
    if (val < RESIDFP_6581_WAVE_OFFSET_MIN) {
        val = RESIDFP_6581_WAVE_OFFSET_MIN;
    } else if (val > RESIDFP_6581_WAVE_OFFSET_MAX) {
        val = RESIDFP_6581_WAVE_OFFSET_MAX;
    }
    sid_residfp_6581_wave_offset = val;
    residfp_set_wave_offset(val);
    return 0;
}

/* 6581 cutoff curve shape knot (param = knot index): applied live */
static int set_sid_residfp_6581_curve_knot(int val, void *param)
{
    int k = vice_ptr_to_int(param);

    if (val < RESIDFP_6581_CURVE_KNOT_MIN) {
        val = RESIDFP_6581_CURVE_KNOT_MIN;
    } else if (val > RESIDFP_6581_CURVE_KNOT_MAX) {
        val = RESIDFP_6581_CURVE_KNOT_MAX;
    }
    sid_residfp_6581_curve_knot[k] = val;
    residfp_set_curve_knot(k, val);
    return 0;
}

/* resonance strength (both models): applied live */
static int set_sid_residfp_resonance_strength(int val, void *param)
{
    if (val < RESIDFP_RESONANCE_STRENGTH_MIN) {
        val = RESIDFP_RESONANCE_STRENGTH_MIN;
    } else if (val > RESIDFP_RESONANCE_STRENGTH_MAX) {
        val = RESIDFP_RESONANCE_STRENGTH_MAX;
    }
    sid_residfp_resonance_strength = val;
    residfp_set_resonance_strength(val);
    return 0;
}

/* 6581 op-amp gain: applied live */
static int set_sid_residfp_6581_opamp_gain(int val, void *param)
{
    if (val < RESIDFP_6581_OPAMP_GAIN_MIN) {
        val = RESIDFP_6581_OPAMP_GAIN_MIN;
    } else if (val > RESIDFP_6581_OPAMP_GAIN_MAX) {
        val = RESIDFP_6581_OPAMP_GAIN_MAX;
    }
    sid_residfp_6581_opamp_gain = val;
    residfp_set_opamp_gain(val);
    return 0;
}

/* 6581 output stage: applied live, like the op-amp gain */
static int set_sid_residfp_6581_output(int val, void *param)
{
    static const int lo[3] = { RESIDFP_6581_VOLUME_DIV_MIN, RESIDFP_6581_OUT_KR_MIN,
                               RESIDFP_6581_OUT_BODY_MIN };
    static const int hi[3] = { RESIDFP_6581_VOLUME_DIV_MAX, RESIDFP_6581_OUT_KR_MAX,
                               RESIDFP_6581_OUT_BODY_MAX };
    int i = vice_ptr_to_int(param);

    if (val < lo[i]) {
        val = lo[i];
    } else if (val > hi[i]) {
        val = hi[i];
    }
    sid_residfp_6581_output[i] = val;
    residfp_set_output_stage(sid_residfp_6581_output[0], sid_residfp_6581_output[1],
                             sid_residfp_6581_output[2]);
    return 0;
}

static int set_sid_residfp_6581_old_caps(int val, void *param)
{
    sid_residfp_6581_old_caps = val ? 1 : 0;

    sid_state_changed = 1;

    return 0;
}

/* reSIDfp adds a little noise to its output, like a real chip's own
   background noise (the 8580 at the measured chips' level); 0 = off */
static int set_sid_residfp_output_noise(int val, void *param)
{
    sid_residfp_output_noise = val ? 1 : 0;

    sid_state_changed = 1;

    return 0;
}

#endif

#ifdef HAVE_HARDSID
static int set_sid_hardsid_main(int val, void *param)
{
    sid_hardsid_main = (unsigned int)val;
    hardsid_set_device(0, sid_hardsid_main);

    return 0;
}

static int set_sid_hardsid_right(int val, void *param)
{
    sid_hardsid_right = (unsigned int)val;
    hardsid_set_device(1, sid_hardsid_right);

    return 0;
}
#endif

#ifdef HAVE_USBSID
static int set_sid_usbsid_readmode(int val, void *param)
{
    if (val < 0 || val > 1) {
        return -1;
    }

    sid_usbsid_readmode = val;
    usbsid_set_readmode(sid_usbsid_readmode);

    return 0;
}

static int set_sid_usbsid_audiomode(int val, void *param)
{
    sid_usbsid_audiomode = (unsigned int)val;
    usbsid_set_audiomode(sid_usbsid_audiomode);

    return 0;
}

static int set_sid_usbsid_buffsize(int val, void *param)
{
    sid_usbsid_buffsize = (unsigned int)val;
    usbsid_drv_set_buffsize(sid_usbsid_buffsize);

    return 0;
}

static int set_sid_usbsid_diffsize(int val, void *param)
{
    sid_usbsid_diffsize = (unsigned int)val;
    usbsid_drv_set_diffsize(sid_usbsid_diffsize);

    return 0;
}

/* Comma separated board serials, max 4, "" = first board only */
static int set_sid_usbsid_boards(const char *val, void *param)
{
    if (util_string_set(&sid_usbsid_boards, val) == 0) {
        /* Changed list: sound_flush() runs sid_init() on emulation thread,
         * sid_sound_machine_init() -> usbsid_open() closes + opens boards */
        sid_state_changed = 1;
    }

    return 0;
}
#endif


#ifdef HAVE_RESID
static int sid_enabled = 1;

void sid_set_enable(int value)
{
    int val = value ? 1 : 0;
    if (val == sid_enabled) {
        return;
    }

#ifdef HAVE_FASTSID
    if (val) {
        sid_engine_set(SID_ENGINE_FASTSID);
    } else
#endif

#ifdef HAVE_USBSID
    if (val) {
        sid_engine_set(SID_ENGINE_USBSID);
    } else
#endif

    {
        sid_engine_set(sid_engine);
    }
    sid_enabled = val;
    sid_state_changed = 1;
}
#endif

#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV) || defined(HAVE_RESIDFP)
static const resource_int_t resid_resources_int[] = {
    { "SidResidSampling", SID_RESID_SAMPLING_RESAMPLING, RES_EVENT_NO, NULL,
      &sid_resid_sampling, set_sid_resid_sampling, NULL },
#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV)
    { "SidResidEnableRawOutput", 0, RES_EVENT_NO, NULL,
      &sid_resid_enable_raw_output, set_sid_resid_enable_raw_output, NULL },
    { "SidResidPassband", RESID_6581_PASSBAND_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_passband, set_sid_resid_passband, NULL },
    { "SidResidGain", RESID_6581_FILTER_GAIN_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_gain, set_sid_resid_gain, NULL },
    { "SidResidFilterBias", RESID_6581_FILTER_BIAS_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_filter_bias, set_sid_resid_filter_bias, NULL },
    { "SidResid8580Passband", RESID_8580_PASSBAND_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_8580_passband, set_sid_resid_8580_passband, NULL },
    { "SidResid8580Gain", RESID_8580_FILTER_GAIN_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_8580_gain, set_sid_resid_8580_gain, NULL },
    { "SidResid8580FilterBias", RESID_8580_FILTER_BIAS_DEFAULT, RES_EVENT_NO, NULL,
      &sid_resid_8580_filter_bias, set_sid_resid_8580_filter_bias, NULL },
#endif
    RESOURCE_INT_LIST_END
};
#endif

#if defined(HAVE_RESIDFP)
static const resource_int_t residfp_resources_int[] = {
    { "SidResid6581OldCaps", 0, RES_EVENT_NO, NULL,
      &sid_residfp_6581_old_caps, set_sid_residfp_6581_old_caps, NULL },
    { "SidResidOutputNoise", 1, RES_EVENT_NO, NULL,
      &sid_residfp_output_noise, set_sid_residfp_output_noise, NULL },
    { "SidResid6581FilterCurve", RESIDFP_6581_FILTER_CURVE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_filter_curve, set_sid_residfp_6581_filter_curve, NULL },
    { "SidResid6581FilterRange", RESIDFP_6581_FILTER_RANGE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_filter_range, set_sid_residfp_6581_filter_range, NULL },
    { "SidResid8580FilterCurve", RESIDFP_8580_FILTER_CURVE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_8580_filter_curve, set_sid_residfp_8580_filter_curve, NULL },
    { "SidResid8580Resonance", RESIDFP_8580_RESONANCE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_8580_resonance, set_sid_residfp_8580_resonance, NULL },
    { "SidResid8580SwitchDC", RESIDFP_8580_SWITCH_DC_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_8580_switch_dc, set_sid_residfp_8580_switch_dc, NULL },
    { "SidResid8580SampleLevel", RESIDFP_8580_SAMPLE_LEVEL_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_8580_sample_level, set_sid_residfp_8580_sample_level, NULL },
    { "SidResidCombinedWaveformStrength", RESIDFP_COMBINED_WAVEFORM_STRENGTH_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_combined_waveform_strength, set_sid_residfp_combined_waveform_strength, NULL },
    { "SidResidFilterC1", RESIDFP_FILTER_CAP_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_filter_c1, set_sid_residfp_filter_cap, (void *)1 },
    { "SidResidFilterC2", RESIDFP_FILTER_CAP_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_filter_c2, set_sid_residfp_filter_cap, (void *)2 },
    { "SidResid6581DacRatio", RESIDFP_6581_DAC_RATIO_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_dac_ratio, set_sid_residfp_6581_dac_ratio, NULL },
    { "SidResid6581DacSlope", RESIDFP_6581_DAC_SLOPE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_dac_slope, set_sid_residfp_6581_dac_slope, NULL },
    { "SidResid6581VthOffset", RESIDFP_6581_VTH_OFFSET_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_vth_offset, set_sid_residfp_6581_vth_offset, NULL },
    { "SidResid6581OpampLoad", RESIDFP_6581_OPAMP_LOAD_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_opamp_load, set_sid_residfp_6581_opamp_load, NULL },
    { "SidResid6581LeakLevel", RESIDFP_6581_LEAK_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_leak, set_sid_residfp_6581_leak, NULL },
    { "SidResid6581LeakEnv0", RESIDFP_6581_ENV_LEAK_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_env_leak, set_sid_residfp_6581_env_leak, NULL },
    { "SidResid6581Snake", RESIDFP_6581_SNAKE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_snake, set_sid_residfp_6581_snake, NULL },
    { "SidResid6581VoiceRange", RESIDFP_6581_VOICE_RANGE_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_voice_range, set_sid_residfp_6581_voice_range, NULL },
    { "SidResid6581VoiceDC", RESIDFP_6581_VOICE_DC_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_voice_dc, set_sid_residfp_6581_voice_dc, NULL },
    { "SidResid6581DacSaturation", RESIDFP_6581_DAC_SATURATION_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_dac_saturation, set_sid_residfp_6581_dac_saturation, NULL },
    { "SidResid6581SummerShift", RESIDFP_6581_SUMMER_SHIFT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_summer_shift, set_sid_residfp_6581_summer_shift, NULL },
    { "SidResid6581SummerSpread", RESIDFP_6581_SUMMER_SPREAD_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_summer_spread, set_sid_residfp_6581_summer_spread, NULL },
    { "SidResid6581MixerSpread", RESIDFP_6581_MIXER_SPREAD_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_mixer_spread, set_sid_residfp_6581_mixer_spread, NULL },
    { "SidResid6581SwitchDC", RESIDFP_6581_SWITCH_DC_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_switch_dc, set_sid_residfp_6581_switch_dc, NULL },
    { "SidResid6581VolumeSteps", RESIDFP_6581_VOLUME_STEPS_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_volume_steps, set_sid_residfp_6581_volume_steps, NULL },
    { "SidResid6581ResonanceQ", RESIDFP_6581_RESONANCE_Q_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_resonance_q, set_sid_residfp_6581_resonance_q, NULL },
    { "SidResid6581WaveOffset", RESIDFP_6581_WAVE_OFFSET_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_wave_offset, set_sid_residfp_6581_wave_offset, NULL },
    { "SidResid6581CurveK0", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[0], set_sid_residfp_6581_curve_knot, (void *)0 },
    { "SidResid6581CurveK1", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[1], set_sid_residfp_6581_curve_knot, (void *)1 },
    { "SidResid6581CurveK2", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[2], set_sid_residfp_6581_curve_knot, (void *)2 },
    { "SidResid6581CurveK3", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[3], set_sid_residfp_6581_curve_knot, (void *)3 },
    { "SidResid6581CurveK4", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[4], set_sid_residfp_6581_curve_knot, (void *)4 },
    { "SidResid6581CurveK5", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[5], set_sid_residfp_6581_curve_knot, (void *)5 },
    { "SidResid6581CurveK6", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[6], set_sid_residfp_6581_curve_knot, (void *)6 },
    { "SidResid6581CurveK7", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[7], set_sid_residfp_6581_curve_knot, (void *)7 },
    { "SidResid6581CurveK8", RESIDFP_6581_CURVE_KNOT_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_curve_knot[8], set_sid_residfp_6581_curve_knot, (void *)8 },
    { "SidResidResonanceStrength", RESIDFP_RESONANCE_STRENGTH_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_resonance_strength, set_sid_residfp_resonance_strength, NULL },
    { "SidResid6581OpampGain", RESIDFP_6581_OPAMP_GAIN_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_opamp_gain, set_sid_residfp_6581_opamp_gain, NULL },
    { "SidResid6581VolumeDiv", RESIDFP_6581_VOLUME_DIV_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_output[0], set_sid_residfp_6581_output, (void *)0 },
    { "SidResid6581OutputStage", RESIDFP_6581_OUT_KR_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_output[1], set_sid_residfp_6581_output, (void *)1 },
    { "SidResid6581OutputBody", RESIDFP_6581_OUT_BODY_DEFAULT, RES_EVENT_NO, NULL,
      &sid_residfp_6581_output[2], set_sid_residfp_6581_output, (void *)2 },
    RESOURCE_INT_LIST_END
};
#endif

static resource_int_t common_resources_int[] = {
    /* CAUTION: position is hardcoded below */
#if defined (HAVE_RESIDFP)
    { "SidEngine", SID_ENGINE_DEFAULT,
      RES_EVENT_STRICT, (resource_value_t)SID_ENGINE_RESIDFP,
      &sid_engine, set_sid_engine, NULL },
#elif defined (HAVE_RESID)
    { "SidEngine", SID_ENGINE_DEFAULT,
      RES_EVENT_STRICT, (resource_value_t)SID_ENGINE_RESID,
      &sid_engine, set_sid_engine, NULL },
#else
    { "SidEngine", SID_ENGINE_DEFAULT,
      RES_EVENT_STRICT, (resource_value_t)SID_ENGINE_FASTSID,
      &sid_engine, set_sid_engine, NULL },
#endif
#if defined(HAVE_FASTSID) || defined(HAVE_RESID) || defined(HAVE_RESIDFP) || defined(HAVE_RESID_DTV)
    { "SidFilters", 1, RES_EVENT_SAME, NULL,
      &sid_filters_enabled, set_sid_filters_enabled, NULL },
#endif
    /* CAUTION: position is hardcoded below */
    { "SidModel", SID_MODEL_DEFAULT, RES_EVENT_SAME, NULL,
      &sid_model, set_sid_model, NULL },
    RESOURCE_INT_LIST_END
};

#ifdef HAVE_HARDSID
/* FIXME: resources are not documented */
static const resource_int_t hardsid_resources_int[] = {
    { "SidHardSIDMain", 0, RES_EVENT_STRICT, (resource_value_t)0,
      &sid_hardsid_main, set_sid_hardsid_main, NULL },
    { "SidHardSIDRight", 1, RES_EVENT_NO, NULL,
      &sid_hardsid_right, set_sid_hardsid_right, NULL },
    RESOURCE_INT_LIST_END
};
#endif

#ifdef HAVE_USBSID
static const resource_int_t usbsid_resources_int[] = {
    { "SidUSBSIDReadMode", 0, RES_EVENT_NO, NULL,
      &sid_usbsid_readmode, set_sid_usbsid_readmode, NULL },
    { "SidUSBSIDAudioMode", 0, RES_EVENT_NO, NULL,
      &sid_usbsid_audiomode, set_sid_usbsid_audiomode, NULL },
    { "SidUSBSIDDiffSize", 64, RES_EVENT_NO, NULL,
      &sid_usbsid_diffsize, set_sid_usbsid_diffsize, NULL },
    { "SidUSBSIDBufferSize", 8192, RES_EVENT_NO, NULL,
      &sid_usbsid_buffsize, set_sid_usbsid_buffsize, NULL },
    RESOURCE_INT_LIST_END
};

static const resource_string_t usbsid_resources_string[] = {
    { "SidUSBSIDBoards", "", RES_EVENT_NO, NULL,
      &sid_usbsid_boards, set_sid_usbsid_boards, NULL },
    RESOURCE_STRING_LIST_END
};
#endif


static int set_sid_panning(int val, void *param)
{
    sid_panning = val ? 1 : 0;
    return 0;
}

static int set_sid_pan(int val, void *param)
{
    int chipno = vice_ptr_to_int(param);

    if (val < -100 || val > 100) {
        return -1;
    }
    sid_pan[chipno] = val;
    return 0;
}

static const resource_int_t stereo_resources_int[] = {
    { "SidStereo", 0, RES_EVENT_SAME, NULL,
      &sid_stereo, set_sid_stereo, NULL },
    { "SidPanning", 0, RES_EVENT_NO, NULL,
      &sid_panning, set_sid_panning, NULL },
    { "SidPan", 0, RES_EVENT_NO, NULL,
      &sid_pan[0], set_sid_pan, (void *)0 },
    RESOURCE_INT_LIST_END
};

/* Own chip profile of the extra SIDs (reSIDfp 6581): SidNProfile is the
   profile's name ("" = the settings of the first SID), SidNProfileData its
   values "Resource=value;..." (the UI fills it in from its profile list; any
   value it doesn't name is the default). [0]: SidProfile, the name of the
   profile SID #1 was last set to (only for the UI to show it again: SID #1's
   values are its own resources). */
static char *sid_chip_profile_name[SOUND_SIDS_MAX];
static char *sid_chip_profile_data[SOUND_SIDS_MAX];

/* bumped on every change of SidNProfileData: a SID with its own profile picks
   the new values up while it plays (no SID re-init) */
static unsigned int sid_chip_profile_gen[SOUND_SIDS_MAX];

static int set_sid_chip_profile_name(const char *val, void *param)
{
    int chipno = vice_ptr_to_int(param);

    if (util_string_set(&sid_chip_profile_name[chipno], val != NULL ? val : "") == 0) {
        sid_state_changed = 1;
    }
    return 0;
}

/* SidProfile: SID #1's profile name, kept for the UI; the sound doesn't
   change with it */
static int set_sid_first_profile_name(const char *val, void *param)
{
    util_string_set(&sid_chip_profile_name[0], val != NULL ? val : "");
    return 0;
}

static resource_string_t sid_first_profile_resources_string[] = {
    { "SidProfile", "6581 average (22 chips)", RES_EVENT_NO, NULL,
      &sid_chip_profile_name[0], set_sid_first_profile_name, NULL },
    RESOURCE_STRING_LIST_END
};

static int set_sid_chip_profile_data(const char *val, void *param)
{
    int chipno = vice_ptr_to_int(param);

    if (util_string_set(&sid_chip_profile_data[chipno], val != NULL ? val : "") == 0) {
        /* a SID that uses it applies it while it plays; one that doesn't
           (name empty) gets it when its name is set */
        sid_chip_profile_gen[chipno]++;
    }
    return 0;
}

/** \brief  Generation of a SID's profile values (changes with every
 *          SidNProfileData change)
 *
 * \param[in]  chipno  number of the SID, 0 for the first
 */
unsigned int sid_get_chip_profile_gen(int chipno)
{
    if (chipno <= 0 || chipno >= SOUND_SIDS_MAX) {
        return 0;
    }
    return sid_chip_profile_gen[chipno];
}

/** \brief  Get the own chip profile of a SID
 *
 * \param[in]  chipno  number of the SID, 0 for the first
 *
 * \return  the profile's values ("Resource=value;...", may be empty: all
 *          defaults), or NULL when the SID uses the settings of the first SID
 */
const char *sid_get_chip_profile_data(int chipno)
{
    if (chipno <= 0 || chipno >= SOUND_SIDS_MAX
        || sid_chip_profile_name[chipno] == NULL
        || sid_chip_profile_name[chipno][0] == '\0') {
        return NULL;
    }
    return sid_chip_profile_data[chipno] != NULL ? sid_chip_profile_data[chipno] : "";
}

/* template for Sid2Profile/Sid2ProfileData and up */
static resource_string_t sid_profile_resources_string[] = {
    { NULL, "", RES_EVENT_NO, NULL,
      NULL, set_sid_chip_profile_name, NULL },
    { NULL, "", RES_EVENT_NO, NULL,
      NULL, set_sid_chip_profile_data, NULL },
    RESOURCE_STRING_LIST_END
};

static int sid_profile_resources_init(void)
{
    int chipno;
    int result;

    if (resources_register_string(sid_first_profile_resources_string) < 0) {
        return -1;
    }
    for (chipno = 1; chipno < SOUND_SIDS_MAX; chipno++) {
        sid_profile_resources_string[0].name = lib_msprintf("Sid%dProfile", chipno + 1);
        sid_profile_resources_string[0].value_ptr = &sid_chip_profile_name[chipno];
        sid_profile_resources_string[0].param = vice_int_to_ptr(chipno);
        sid_profile_resources_string[1].name = lib_msprintf("Sid%dProfileData", chipno + 1);
        sid_profile_resources_string[1].value_ptr = &sid_chip_profile_data[chipno];
        sid_profile_resources_string[1].param = vice_int_to_ptr(chipno);
        result = resources_register_string(sid_profile_resources_string);
        lib_free(sid_profile_resources_string[0].name);
        lib_free(sid_profile_resources_string[1].name);
        if (result < 0) {
            return -1;
        }
    }
    return 0;
}

/* template for Sid2Pan and up, registered once for each SID but the first */
static resource_int_t sid_pan_resources_int[] = {
    { NULL, 0, RES_EVENT_NO, NULL,
      NULL, set_sid_pan, NULL },
    RESOURCE_INT_LIST_END
};

static int sid_pan_resources_init(void)
{
    int chipno;
    int result;

    for (chipno = 1; chipno < SOUND_SIDS_MAX; chipno++) {
        sid_pan_resources_int[0].name = lib_msprintf("Sid%dPan", chipno + 1);
        sid_pan_resources_int[0].value_ptr = &sid_pan[chipno];
        sid_pan_resources_int[0].param = vice_int_to_ptr(chipno);
        result = resources_register_int(sid_pan_resources_int);
        lib_free(sid_pan_resources_int[0].name);
        if (result < 0) {
            return -1;
        }
    }
    return 0;
}

/* template for Sid2Model and up, registered once for each SID but the first */
static resource_int_t sid_chip_model_resources_int[] = {
    { NULL, SID_MODEL_SAME_AS_FIRST, RES_EVENT_SAME, NULL,
      NULL, set_sid_chip_model, NULL },
    RESOURCE_INT_LIST_END
};

static int sid_chip_model_resources_init(void)
{
    int chipno;
    int result;

    for (chipno = 1; chipno < SOUND_SIDS_MAX; chipno++) {
        sid_chip_model_resources_int[0].name = lib_msprintf("Sid%dModel", chipno + 1);
        sid_chip_model_resources_int[0].value_ptr = &sid_chip_model[chipno];
        sid_chip_model_resources_int[0].param = vice_int_to_ptr(chipno);
        result = resources_register_int(sid_chip_model_resources_int);
        lib_free(sid_chip_model_resources_int[0].name);
        if (result < 0) {
            return -1;
        }
    }
    return 0;
}

#if defined(HAVE_RESIDFP)
/* VICE's factory defaults for reSIDfp (user, 15 Dec 2026): the average chips,
 * from every recorded chip since 18 Dec 2026: the
 * "6581 average (22 chips)" and "8580 average (10 chips)" profiles
 * (libresidfp chip_profiles_*.inc). Every
 * resource keeps stock reSIDfp's value as its profile base (residfp_stock[],
 * sid_residfp_profile_base()), so chip profiles, profile files and saved
 * settings sound as before. The fit tools set VICE_RESIDFP_STOCK_DEFAULTS=1 to
 * keep stock reSIDfp's defaults. v2 and v1 = the defaults of SidResidDefaults 2
 * (3.10-gsync-28 to 3.11-grue-47) and 1 (3.10-gsync-27: "6581 average (16
 * chips)" and "8580 average (5 chips)"); RESIDFP_STOCK = stock reSIDfp's
 * value. No chip profile holds a value that is here and differs from v2 or v1
 * (the migration below tells a default from a saved value by the value);
 * SwitchDC and VolumeSteps are in no older file. */
#define RESIDFP_STOCK (-0x7fffffff)
static const struct {
    const char *name;
    int value;
    int v2;
    int v1;
} residfp_average[] = {
    { "SidResid6581FilterCurve", 0, 0, 0 },
    { "SidResid6581FilterRange", 642, 602, 670 },
    { "SidResid6581DacRatio", 2213, 2213, 2213 },
    { "SidResid6581Snake", 993, 993, 915 },
    { "SidResid6581OpampGain", 891, 891, 874 },
    { "SidResid6581ResonanceQ", 979, 979, 1087 },
    { "SidResid6581WaveOffset", 1524, 1524, 1568 },
    { "SidResid6581VoiceRange", 1660, 1544, 1604 },
    { "SidResid6581SummerSpread", 1704, 1704, 1312 },
    { "SidResid6581SummerShift", 5, -94, -100 },
    { "SidResid6581MixerSpread", 999, 634, RESIDFP_STOCK },
    { "SidResid6581SwitchDC", -1100, RESIDFP_STOCK, RESIDFP_STOCK },
    { "SidResid6581VolumeSteps", 1, RESIDFP_STOCK, RESIDFP_STOCK },
    { "SidResid6581CurveK0", 484, 684, 582 },
    { "SidResid6581CurveK1", 492, 492, 137 },
    { "SidResid6581CurveK2", 68, 74, -62 },
    { "SidResid6581CurveK3", -238, -243, -348 },
    { "SidResid6581CurveK4", -396, -396, -515 },
    { "SidResid6581CurveK5", -436, -436, -628 },
    { "SidResid6581CurveK6", -538, -538, -554 },
    { "SidResid6581CurveK7", -38, -38, 69 },
    { "SidResid6581CurveK8", -217, -217, -207 },
    { "SidResid6581DacSlope", 1828, 1828, 1839 },
    { "SidResid6581VthOffset", 1, 1, 1 },
    { "SidResid6581DacSaturation", 0, 0, 0 },
    { "SidResid8580FilterCurve", 497, 497, 514 },
    { "SidResid8580Resonance", 1037, 1037, 974 },
    { "SidResid8580SwitchDC", -50, -137, -137 },
    { "SidResid8580SampleLevel", 24, 24, 34 },
};

/* stock reSIDfp's values of the resources above (their registered factory values) */
static int residfp_stock[sizeof residfp_average / sizeof residfp_average[0]];
static int residfp_stock_valid = 0;

/* make the average chips the factory defaults (after the resources are registered) */
static void residfp_set_average_defaults(void)
{
    const char *env = getenv("VICE_RESIDFP_STOCK_DEFAULTS");
    size_t i;

    for (i = 0; i < sizeof residfp_average / sizeof residfp_average[0]; i++) {
        if (resources_get_default_value(residfp_average[i].name, &residfp_stock[i]) < 0) {
            log_error(LOG_DEFAULT, "reSIDfp default: no resource %s", residfp_average[i].name);
            residfp_stock[i] = residfp_average[i].value;
        }
    }
    residfp_stock_valid = 1;
    if (env != NULL && *env != '\0' && strcmp(env, "0") != 0) {
        return;
    }
    for (i = 0; i < sizeof residfp_average / sizeof residfp_average[0]; i++) {
        resources_set_default_int(residfp_average[i].name, residfp_average[i].value);
        resources_set_int(residfp_average[i].name, residfp_average[i].value);
    }
}

int sid_residfp_profile_base(const char *name, int *value)
{
    size_t i;

    if (residfp_stock_valid) {
        for (i = 0; i < sizeof residfp_average / sizeof residfp_average[0]; i++) {
            if (strcmp(residfp_average[i].name, name) == 0) {
                *value = residfp_stock[i];
                return 0;
            }
        }
    }
    return resources_get_default_value(name, value);
}

/* SidResidDefaults: which reSIDfp defaults the settings file was saved with
   (0 = before 3.10-gsync-27, stock reSIDfp's; 1 = the 16/5-chip averages;
   2 = the averages of every recorded chip, 18 Dec 2026; 3 = the same with the
   levels of $D418 samples measured on real chips, 1 Jan 2027) */
static int residfp_defaults_version = 0;

static int set_residfp_defaults_version(int val, void *param)
{
    residfp_defaults_version = val;
    return 0;
}

static const resource_int_t residfp_defaults_resources_int[] = {
    { "SidResidDefaults", 0, RES_EVENT_NO, NULL,
      &residfp_defaults_version, set_residfp_defaults_version, NULL },
    RESOURCE_INT_LIST_END
};

/* the average profiles' names: now, and SidResidDefaults 1's */
static const char * const residfp_average_names[2][2] = {
    { "6581 average (22 chips)", "8580 average (10 chips)" },
    { "6581 average (16 chips)", "8580 average (5 chips)" }
};

static int residfp_is_average_name(const char *name)
{
    int i;
    int j;

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            if (strcmp(name, residfp_average_names[i][j]) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* One-time move of a settings file saved with older defaults (called on the
 * first reSIDfp start, after the file is loaded). VICE saves only settings
 * that differ from their default, so a file that chose a 6581 (or 8580)
 * profile or moved its sliders lacks the settings that were at that
 * version's default: those now load as the current average chip. For each
 * chip model whose settings show such a choice (a value that isn't the
 * current average's, or the name of a profile other than an average), every
 * setting at the current average's value goes back to the file's own
 * default: stock reSIDfp's (SidResidDefaults 0, before 3.10-gsync-27), the
 * 16/5-chip averages (1) or the 22/10-chip ones up to 3.11-grue-47 (2).
 * Untouched files get the current average chips (and an old average's name
 * the new one). The 6581's SwitchDC and VolumeSteps stay at the new default in
 * any case, except for the "reSIDfp stock" profile: they correct the levels of
 * $D418 samples and hardly touch the music. Then SidResidDefaults = 3 (saved
 * with the file). Without a settings file there is nothing to move: a fresh
 * start with a -resid... option keeps the current defaults. */
#define RESIDFP_DEFAULTS_VERSION 3

void sid_residfp_migrate_defaults(void)
{
    static int done = 0;
    const char *env = getenv("VICE_RESIDFP_STOCK_DEFAULTS");
    const char *profile = NULL;
    const char *groups[2] = { "SidResid6581", "SidResid8580" };
    char *name = NULL;
    int group_chosen[2] = { 0, 0 };
    int stock;
    size_t i;
    int g;

    if (done) {
        return;
    }
    done = 1;
    if (!resources_loaded_from_file()) {
        resources_set_int("SidResidDefaults", RESIDFP_DEFAULTS_VERSION);
        return;
    }
    if (residfp_defaults_version >= RESIDFP_DEFAULTS_VERSION || !residfp_stock_valid
            || (env != NULL && *env != '\0' && strcmp(env, "0") != 0)) {
        return;
    }
    resources_get_string("SidProfile", &profile);
    name = lib_strdup(profile != NULL ? profile : "");
    stock = strcmp(name, "reSIDfp default") == 0 || strcmp(name, "reSIDfp stock") == 0;
    for (g = 0; g < 2; g++) {
        int chosen = 0;
        int moved = 0;

        /* a chip profile by name: an "8580..." is the 8580's choice only */
        if (*name != '\0' && !residfp_is_average_name(name)
                && g == (strncmp(name, "8580", 4) == 0 ? 1 : 0)) {
            chosen = 1;
        }
        for (i = 0; i < sizeof residfp_average / sizeof residfp_average[0]; i++) {
            int v;

            if (strncmp(residfp_average[i].name, groups[g], strlen(groups[g])) == 0
                    && resources_get_int(residfp_average[i].name, &v) == 0
                    && v != residfp_average[i].value) {
                chosen = 1;
            }
        }
        if (!chosen) {
            continue;
        }
        group_chosen[g] = 1;
        for (i = 0; i < sizeof residfp_average / sizeof residfp_average[0]; i++) {
            int v;
            int back = residfp_stock[i];

            if (residfp_defaults_version == 1 && residfp_average[i].v1 != RESIDFP_STOCK) {
                back = residfp_average[i].v1;
            } else if (residfp_defaults_version == 2 && residfp_average[i].v2 != RESIDFP_STOCK) {
                back = residfp_average[i].v2;
            }
            if (!stock && (strcmp(residfp_average[i].name, "SidResid6581SwitchDC") == 0
                           || strcmp(residfp_average[i].name, "SidResid6581VolumeSteps") == 0)) {
                continue;
            }
            if (strncmp(residfp_average[i].name, groups[g], strlen(groups[g])) == 0
                    && resources_get_int(residfp_average[i].name, &v) == 0
                    && v == residfp_average[i].value && v != back) {
                resources_set_int(residfp_average[i].name, back);
                moved++;
            }
        }
        log_message(LOG_DEFAULT, "reSIDfp: settings file from before these defaults (version %d): "
                    "%d %s setting(s) kept at that version's default", residfp_defaults_version,
                    moved, groups[g] + 8);
    }
    if (strcmp(name, "reSIDfp default") == 0) {
        resources_set_string("SidProfile", "reSIDfp stock");
    } else {
        for (g = 0; g < 2; g++) {
            if (!group_chosen[g] && strcmp(name, residfp_average_names[1][g]) == 0) {
                resources_set_string("SidProfile", residfp_average_names[0][g]);
            }
        }
    }
    lib_free(name);
    resources_set_int("SidResidDefaults", RESIDFP_DEFAULTS_VERSION);
}
#else
void sid_residfp_migrate_defaults(void)
{
}

int sid_residfp_profile_base(const char *name, int *value)
{
    return resources_get_default_value(name, value);
}
#endif

int sid_common_resources_init(void)
{
    /* Setup default factory value for sid engine and model. We do this
       here so the default value will not end up in the config file. */

    /* setup the default for sid engine */
#ifdef HAVE_RESIDFP
    common_resources_int[0].factory_value = SID_ENGINE_RESIDFP;
#elif defined(HAVE_RESID)
    common_resources_int[0].factory_value = SID_ENGINE_RESID;
#else
    common_resources_int[0].factory_value = SID_ENGINE_FASTSID;
#endif
    /* setup the default for sid model */
    common_resources_int[2].factory_value = SID_MODEL_6581;
#ifdef HAVE_RESID
    if (machine_class == VICE_MACHINE_C64DTV) {
        common_resources_int[2].factory_value = SID_MODEL_DTVSID;
    } else
#endif
    if ((machine_class == VICE_MACHINE_C128) ||
        (machine_class == VICE_MACHINE_C64) ||
        (machine_class == VICE_MACHINE_C64SC) ||
        (machine_class == VICE_MACHINE_SCPU64)){
        common_resources_int[2].factory_value = SID_MODEL_8580;
    }

#ifdef HAVE_HARDSID
    if (hardsid_available()) {
        if (resources_register_int(hardsid_resources_int) < 0) {
            return -1;
        }
    }
#endif

#ifdef HAVE_USBSID
    if (resources_register_int(usbsid_resources_int) < 0) {
        return -1;
    }
    if (resources_register_string(usbsid_resources_string) < 0) {
        return -1;
    }
#endif

#ifdef HAVE_HARDSIDUSB
    /* Always registered, so a vicerc keeps its settings while the unit is
       unplugged. */
    if (hardsidusb_resources_init() < 0) {
        return -1;
    }
#endif

    return resources_register_int(common_resources_int);
}

int sid_resources_init(void)
{
#if defined(HAVE_RESID) || defined(HAVE_RESID_DTV) || defined(HAVE_RESIDFP)
    if (resources_register_int(resid_resources_int) < 0) {
        return -1;
    }
#endif
#if defined(HAVE_RESIDFP)
    if (resources_register_int(residfp_resources_int) < 0) {
        return -1;
    }
    residfp_set_average_defaults();
    if (resources_register_int(residfp_defaults_resources_int) < 0) {
        return -1;
    }
#endif

    if (resources_register_int(stereo_resources_int) < 0) {
        return -1;
    }
    if (sid_chip_model_resources_init() < 0) {
        return -1;
    }
    if (sid_pan_resources_init() < 0) {
        return -1;
    }
    if (sid_profile_resources_init() < 0) {
        return -1;
    }

    return sid_common_resources_init();
}

/** \brief  Free memory used by SID resources
 *
 * Called from sid_cmdline_options_shutdown(), which every machine with a
 * SID calls in its machine_specific_shutdown().
 */
void sid_resources_shutdown(void)
{
#ifdef HAVE_USBSID
    if (sid_usbsid_boards != NULL) {
        lib_free(sid_usbsid_boards);
        sid_usbsid_boards = NULL;
    }
#endif
}

/* ------------------------------------------------------------------------- */

#ifdef SID_SETTINGS_DIALOG
static sid_engine_model_t *sid_engine_model_list[22];
static int num_sid_engine_models;

#ifdef HAVE_RESID_DTV
static sid_engine_model_t sid_engine_models_resid_dtv[] = {
    { "DTVSID (ReSID-DTV)", SID_RESID_DTVSID },
    { NULL, -1 }
};
#endif

#ifdef HAVE_FASTSID
#if defined(HAVE_RESID) || defined(HAVE_RESIDFP)
static sid_engine_model_t sid_engine_models_fastsid[] = {
    { "6581 (Fast SID)", SID_FASTSID_6581 },
    { "8580 (Fast SID)", SID_FASTSID_8580 },
    { NULL, -1 }
};
#else
static sid_engine_model_t sid_engine_models_fastsid[] = {
    { "6581", SID_FASTSID_6581 },
    { "8580", SID_FASTSID_8580 },
    { NULL, -1 }
};
#endif
#endif

#ifdef HAVE_RESID
#if defined(HAVE_FASTSID) || defined(HAVE_RESIDFP)
static sid_engine_model_t sid_engine_models_resid[] = {
    { "6581 (ReSID)", SID_RESID_6581 },
    { "8580 (ReSID)", SID_RESID_8580 },
    { "8580 + digi boost (ReSID)", SID_RESID_8580D },
    { NULL, -1 }
};
#else
static sid_engine_model_t sid_engine_models_resid[] = {
    { "6581", SID_RESID_6581 },
    { "8580", SID_RESID_8580 },
    { "8580 + digi boost", SID_RESID_8580D },
    { NULL, -1 }
};
#endif
#endif

#ifdef HAVE_RESIDFP
#if defined(HAVE_FASTSID) || defined(HAVE_RESID)
static sid_engine_model_t sid_engine_models_residfp[] = {
    { "6581 (reSIDfp-grue)", SID_RESIDFP_6581 },
    { "8580 (reSIDfp-grue)", SID_RESIDFP_8580 },
    { "8580 + digi boost (reSIDfp-grue)", SID_RESIDFP_8580D },
    { NULL, -1 }
};
#else
static sid_engine_model_t sid_engine_models_residfp[] = {
    { "6581 (reSIDfp-grue)", SID_RESIDFP_6581 },
    { "8580 (reSIDfp-grue)", SID_RESIDFP_8580 },
    { "8580 + digi boost (reSIDfp-grue)", SID_RESIDFP_8580D },
    { NULL, -1 }
};
#endif
#endif

#ifdef HAVE_CATWEASELMKIII
static sid_engine_model_t sid_engine_models_catweaselmkiii[] = {
    { "Catweasel MK3", SID_CATWEASELMKIII },
    { NULL, -1 }
};
#endif

#ifdef HAVE_HARDSID
static sid_engine_model_t sid_engine_models_hardsid[] = {
    { "HardSID", SID_HARDSID },
    { NULL, -1 }
};
#endif

#ifdef HAVE_PARSID
#if !defined(WINDOWS_COMPILE) || (defined(WINDOWS_COMPILE) && defined(HAVE_LIBIEEE1284))
static sid_engine_model_t sid_engine_models_parsid[] = {
    { "ParSID", SID_PARSID },
    { NULL, -1 }
};
#endif
#endif

#ifdef HAVE_USBSID
static sid_engine_model_t sid_engine_models_usbsid[] = {
    { "USBSID-Pico", SID_USBSID },
    { NULL, -1 }
};
#endif

#ifdef HAVE_HARDSIDUSB
/* One entry: the sockets' chips and addresses are set on the HardSID USB
   page, the model doesn't matter (the UIs match it by the engine only). */
static sid_engine_model_t sid_engine_models_hardsidusb[] = {
    { "HardSID USB", SID_HARDSIDUSB },
    { NULL, -1 }
};
#endif

static void add_sid_engine_models(sid_engine_model_t *sid_engine_models)
{
    int i = 0;

    while (sid_engine_models[i].name) {
        sid_engine_model_list[num_sid_engine_models++] = &sid_engine_models[i++];
    }
}

sid_engine_model_t **sid_get_engine_model_list(void)
{
    num_sid_engine_models = 0;

#ifdef HAVE_RESID_DTV
    if (machine_class == VICE_MACHINE_C64DTV) {
        add_sid_engine_models(sid_engine_models_resid_dtv);
    }
#endif

#ifdef HAVE_FASTSID
    add_sid_engine_models(sid_engine_models_fastsid);
#endif

#ifdef HAVE_RESID
    /* Should we have if (machine_class != VICE_MACHINE_C64DTV) here? */
    add_sid_engine_models(sid_engine_models_resid);
#endif

#ifdef HAVE_RESIDFP
    add_sid_engine_models(sid_engine_models_residfp);
#endif

#ifdef HAVE_CATWEASELMKIII
    if (catweaselmkiii_available()) {
        add_sid_engine_models(sid_engine_models_catweaselmkiii);
    }
#endif

#ifdef HAVE_HARDSID
    if (hardsid_available()) {
        add_sid_engine_models(sid_engine_models_hardsid);
    }
#endif

#ifdef HAVE_PARSID
#if !defined(WINDOWS_COMPILE) || (defined(WINDOWS_COMPILE) && defined(HAVE_LIBIEEE1284))
    if (parsid_available()) {
        add_sid_engine_models(sid_engine_models_parsid);
    }
#endif
#endif

#ifdef HAVE_USBSID
    if (usbsid_available()) {
        add_sid_engine_models(sid_engine_models_usbsid);
    }
#endif

#ifdef HAVE_HARDSIDUSB
    /* The C64 family and the C128 (the SID runs at the CPU's clock there);
       always listed, whether a unit is plugged in or not. */
    if (hardsidusb_machine_supported()) {
        add_sid_engine_models(sid_engine_models_hardsidusb);
    }
#endif

    sid_engine_model_list[num_sid_engine_models] = NULL;

    return sid_engine_model_list;
}
#endif /* SID_SETTINGS_DIALOG */

static int sid_check_engine_model(int engine, int model)
{
    DBG(("sid_check_engine_model SidEngine:%d SidModel:%d\n", engine, model));
    switch (engine) {
        case SID_ENGINE_CATWEASELMKIII:
        case SID_ENGINE_HARDSID:
        case SID_ENGINE_PARSID:
        case SID_ENGINE_USBSID:
#ifdef HAVE_HARDSIDUSB
        case SID_ENGINE_HARDSIDUSB:     /* any model: the sockets decide */
#endif
            return 0;
        default:
            break;
    }

    switch (engine << 8 | model) {
#ifdef HAVE_FASTSID
        case SID_FASTSID_6581:
        case SID_FASTSID_8580:
#endif
#ifdef HAVE_RESID
        case SID_RESID_6581:
        case SID_RESID_8580:
        case SID_RESID_8580D:
#endif
#ifdef HAVE_RESIDFP
        case SID_RESIDFP_6581:
        case SID_RESIDFP_8580:
        case SID_RESIDFP_8580D:
#endif
#if defined(HAVE_FASTSID) || defined(HAVE_RESID) || defined(HAVE_RESIDFP)
            return 0;
#endif
#ifdef HAVE_RESID_DTV
        case SID_RESID_DTVSID:
            if (machine_class == VICE_MACHINE_C64DTV) {
                return 0;
            } else {
                return -1;
            }
#endif
        default:
            return -1;
    }
}

int sid_set_engine_model(int engine, int model)
{
    DBG(("sid_set_engine_model SidEngine:%d SidModel:%d\n", engine, model));
    if (sid_check_engine_model(engine, model) < 0) {
        return -1;
    }
    resources_set_int("SidEngine", engine);
    resources_set_int("SidModel", model);

    return 0;
}
