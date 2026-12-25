# Copyright 2026 Malloc SAS. All rights reserved.
# Use of this source code is governed by a MIT license
# that can be found in the LICENSE file.

# The audio processing of WebRTC (echo cancellation, noise suppression, gain), from
# the release of https://gitlab.freedesktop.org/pulseaudio/webrtc-audio-processing,
# built here rather than by its Meson : the lists are the ones of its meson.build files
# (v2.1), for macOS, iOS, Linux and Windows on arm64 and x86_64. One static library, with what it
# uses of abseil (ABSL_DIR) : abseil's own namespace (absl::lts_20240722) keeps it apart
# from the one V8 has (absl::).

cmake_minimum_required(VERSION 3.25)
project(webrtc-audio-processing C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)

if(NOT ABSL_DIR OR NOT WEBRTC_AP_SRC)
    message(FATAL_ERROR "WEBRTC_AP_SRC and ABSL_DIR : the sources of the library and of abseil")
endif()

set(w ${WEBRTC_AP_SRC}/webrtc)

# {{{ Platform
set(defines WEBRTC_LIBRARY_IMPL WEBRTC_APM_DEBUG_DUMP=0 NDEBUG)
if(APPLE)
    list(APPEND defines WEBRTC_POSIX WEBRTC_MAC)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        list(APPEND defines WEBRTC_IOS)
    endif()
elseif(WIN32)
    list(APPEND defines WEBRTC_WIN NOMINMAX _USE_MATH_DEFINES _WINSOCKAPI_)
else()
    list(APPEND defines WEBRTC_POSIX WEBRTC_LINUX)
endif()

set(arm64 OFF)
set(x86 OFF)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" OR CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    set(arm64 ON)
    list(APPEND defines WEBRTC_ARCH_ARM64 WEBRTC_HAS_NEON)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(x86 ON)
    # The AVX2 code is in files of its own, chosen when the processor has it
    list(APPEND defines WEBRTC_ENABLE_AVX2)
else()
    message(FATAL_ERROR "Not a processor nidium builds for : ${CMAKE_SYSTEM_PROCESSOR}")
endif()
# }}}

# {{{ abseil
set(absl_sources
    base/internal/raw_logging.cc
    base/internal/throw_delegate.cc
    numeric/int128.cc
    strings/ascii.cc
    strings/charconv.cc
    strings/internal/charconv_bigint.cc
    strings/internal/charconv_parse.cc
    strings/internal/memutil.cc
    strings/match.cc
    strings/numbers.cc
    strings/str_cat.cc)
list(TRANSFORM absl_sources PREPEND ${ABSL_DIR}/absl/)
# }}}

# {{{ webrtc/rtc_base, webrtc/api, webrtc/system_wrappers
set(sources
    rtc_base/checks.cc
    rtc_base/containers/flat_tree.cc
    rtc_base/event.cc
    rtc_base/event_tracer.cc
    rtc_base/experiments/field_trial_parser.cc
    rtc_base/logging.cc
    rtc_base/memory/aligned_malloc.cc
    rtc_base/platform_thread.cc
    rtc_base/platform_thread_types.cc
    rtc_base/race_checker.cc
    rtc_base/random.cc
    rtc_base/string_encode.cc
    rtc_base/string_to_number.cc
    rtc_base/string_utils.cc
    rtc_base/strings/string_builder.cc
    rtc_base/synchronization/sequence_checker_internal.cc
    rtc_base/synchronization/yield_policy.cc
    rtc_base/system/file_wrapper.cc
    rtc_base/system_time.cc
    rtc_base/time_utils.cc
    rtc_base/zero_memory.cc

    api/audio/audio_frame.cc
    api/audio/audio_processing.cc
    api/audio/audio_processing_statistics.cc
    api/audio/channel_layout.cc
    api/audio/echo_canceller3_config.cc
    api/rtp_headers.cc
    api/rtp_packet_info.cc
    api/task_queue/task_queue_base.cc
    api/units/frequency.cc
    api/units/time_delta.cc
    api/units/timestamp.cc
    api/video/color_space.cc
    api/video/hdr_metadata.cc
    api/video/video_content_type.cc
    api/video/video_timing.cc

    system_wrappers/source/cpu_features.cc
    system_wrappers/source/denormal_disabler.cc
    system_wrappers/source/field_trial.cc
    system_wrappers/source/metrics.cc
    system_wrappers/source/sleep.cc)
# }}}

# {{{ webrtc/common_audio
list(APPEND sources
    common_audio/audio_converter.cc
    common_audio/audio_util.cc
    common_audio/channel_buffer.cc
    common_audio/fir_filter_c.cc
    common_audio/fir_filter_factory.cc
    common_audio/resampler/push_resampler.cc
    common_audio/resampler/push_sinc_resampler.cc
    common_audio/resampler/resampler.cc
    common_audio/resampler/sinc_resampler.cc
    common_audio/resampler/sinusoidal_linear_chirp_source.cc
    common_audio/ring_buffer.c
    common_audio/signal_processing/auto_correlation.c
    common_audio/signal_processing/auto_corr_to_refl_coef.c
    common_audio/signal_processing/complex_bit_reverse.c
    common_audio/signal_processing/complex_fft.c
    common_audio/signal_processing/copy_set_operations.c
    common_audio/signal_processing/cross_correlation.c
    common_audio/signal_processing/division_operations.c
    common_audio/signal_processing/dot_product_with_scale.cc
    common_audio/signal_processing/downsample_fast.c
    common_audio/signal_processing/filter_ar.c
    common_audio/signal_processing/filter_ar_fast_q12.c
    common_audio/signal_processing/energy.c
    common_audio/signal_processing/filter_ma_fast_q12.c
    common_audio/signal_processing/get_hanning_window.c
    common_audio/signal_processing/get_scaling_square.c
    common_audio/signal_processing/ilbc_specific_functions.c
    common_audio/signal_processing/levinson_durbin.c
    common_audio/signal_processing/lpc_to_refl_coef.c
    common_audio/signal_processing/min_max_operations.c
    common_audio/signal_processing/randomization_functions.c
    common_audio/signal_processing/real_fft.c
    common_audio/signal_processing/refl_coef_to_lpc.c
    common_audio/signal_processing/resample_48khz.c
    common_audio/signal_processing/resample_by_2.c
    common_audio/signal_processing/resample_by_2_internal.c
    common_audio/signal_processing/resample.c
    common_audio/signal_processing/resample_fractional.c
    common_audio/signal_processing/spl_init.c
    common_audio/signal_processing/spl_inl.c
    common_audio/signal_processing/splitting_filter.c
    common_audio/signal_processing/spl_sqrt.c
    common_audio/signal_processing/sqrt_of_one_minus_x_squared.c
    common_audio/signal_processing/vector_scaling_operations.c
    common_audio/smoothing_filter.cc
    common_audio/third_party/ooura/fft_size_128/ooura_fft.cc
    common_audio/third_party/ooura/fft_size_256/fft4g.cc
    common_audio/third_party/spl_sqrt_floor/spl_sqrt_floor.c
    common_audio/vad/vad.cc
    common_audio/vad/vad_core.c
    common_audio/vad/vad_filterbank.c
    common_audio/vad/vad_gmm.c
    common_audio/vad/vad_sp.c
    common_audio/vad/webrtc_vad.c)
if(arm64)
    list(APPEND sources
        common_audio/fir_filter_neon.cc
        common_audio/resampler/sinc_resampler_neon.cc
        common_audio/signal_processing/cross_correlation_neon.c
        common_audio/signal_processing/downsample_fast_neon.c
        common_audio/signal_processing/min_max_operations_neon.c
        common_audio/third_party/ooura/fft_size_128/ooura_fft_neon.cc)
endif()
set(sse2_sources
    common_audio/fir_filter_sse.cc
    common_audio/resampler/sinc_resampler_sse.cc
    common_audio/third_party/ooura/fft_size_128/ooura_fft_sse2.cc)
set(avx2_sources
    common_audio/fir_filter_avx2.cc
    common_audio/resampler/sinc_resampler_avx2.cc
    modules/audio_processing/aec3/adaptive_fir_filter_avx2.cc
    modules/audio_processing/aec3/adaptive_fir_filter_erl_avx2.cc
    modules/audio_processing/aec3/fft_data_avx2.cc
    modules/audio_processing/aec3/matched_filter_avx2.cc
    modules/audio_processing/aec3/vector_math_avx2.cc
    modules/audio_processing/agc2/rnn_vad/vector_math_avx2.cc)
# }}}

# {{{ webrtc/third_party, webrtc/modules
list(APPEND sources
    third_party/pffft/src/pffft.c
    third_party/rnnoise/src/rnn_vad_weights.cc
    modules/third_party/fft/fft.c
    modules/audio_coding/codecs/isac/main/source/filter_functions.c
    modules/audio_coding/codecs/isac/main/source/isac_vad.c
    modules/audio_coding/codecs/isac/main/source/pitch_estimator.c
    modules/audio_coding/codecs/isac/main/source/pitch_filter.c)

set(apm
    aec_dump/null_aec_dump_factory.cc
    aec3/adaptive_fir_filter.cc
    aec3/adaptive_fir_filter_erl.cc
    aec3/aec3_common.cc
    aec3/aec3_fft.cc
    aec3/aec_state.cc
    aec3/alignment_mixer.cc
    aec3/api_call_jitter_metrics.cc
    aec3/block_buffer.cc
    aec3/block_delay_buffer.cc
    aec3/block_framer.cc
    aec3/block_processor.cc
    aec3/block_processor_metrics.cc
    aec3/clockdrift_detector.cc
    aec3/coarse_filter_update_gain.cc
    aec3/comfort_noise_generator.cc
    aec3/config_selector.cc
    aec3/decimator.cc
    aec3/dominant_nearend_detector.cc
    aec3/downsampled_render_buffer.cc
    aec3/echo_audibility.cc
    aec3/echo_canceller3.cc
    aec3/echo_path_delay_estimator.cc
    aec3/echo_path_variability.cc
    aec3/echo_remover.cc
    aec3/echo_remover_metrics.cc
    aec3/erle_estimator.cc
    aec3/erl_estimator.cc
    aec3/fft_buffer.cc
    aec3/filter_analyzer.cc
    aec3/frame_blocker.cc
    aec3/fullband_erle_estimator.cc
    aec3/matched_filter.cc
    aec3/matched_filter_lag_aggregator.cc
    aec3/moving_average.cc
    aec3/multi_channel_content_detector.cc
    aec3/refined_filter_update_gain.cc
    aec3/render_buffer.cc
    aec3/render_delay_buffer.cc
    aec3/render_delay_controller.cc
    aec3/render_delay_controller_metrics.cc
    aec3/render_signal_analyzer.cc
    aec3/residual_echo_estimator.cc
    aec3/reverb_decay_estimator.cc
    aec3/reverb_frequency_response.cc
    aec3/reverb_model.cc
    aec3/reverb_model_estimator.cc
    aec3/signal_dependent_erle_estimator.cc
    aec3/spectrum_buffer.cc
    aec3/stationarity_estimator.cc
    aec3/subband_erle_estimator.cc
    aec3/subband_nearend_detector.cc
    aec3/subtractor.cc
    aec3/subtractor_output_analyzer.cc
    aec3/subtractor_output.cc
    aec3/suppression_filter.cc
    aec3/suppression_gain.cc
    aec3/transparent_mode.cc
    aecm/aecm_core.cc
    aecm/aecm_core_c.cc
    aecm/echo_control_mobile.cc
    agc/agc.cc
    agc/agc_manager_direct.cc
    agc/legacy/analog_agc.cc
    agc/legacy/digital_agc.cc
    agc/loudness_histogram.cc
    agc/utility.cc
    agc2/adaptive_digital_gain_controller.cc
    agc2/agc2_testing_common.cc
    agc2/biquad_filter.cc
    agc2/clipping_predictor.cc
    agc2/clipping_predictor_level_buffer.cc
    agc2/compute_interpolated_gain_curve.cc
    agc2/cpu_features.cc
    agc2/fixed_digital_level_estimator.cc
    agc2/gain_applier.cc
    agc2/input_volume_controller.cc
    agc2/input_volume_stats_reporter.cc
    agc2/interpolated_gain_curve.cc
    agc2/limiter.cc
    agc2/limiter_db_gain_curve.cc
    agc2/noise_level_estimator.cc
    agc2/rnn_vad/auto_correlation.cc
    agc2/rnn_vad/features_extraction.cc
    agc2/rnn_vad/lp_residual.cc
    agc2/rnn_vad/pitch_search.cc
    agc2/rnn_vad/pitch_search_internal.cc
    agc2/rnn_vad/rnn.cc
    agc2/rnn_vad/rnn_fc.cc
    agc2/rnn_vad/rnn_gru.cc
    agc2/rnn_vad/spectral_features.cc
    agc2/rnn_vad/spectral_features_internal.cc
    agc2/saturation_protector.cc
    agc2/saturation_protector_buffer.cc
    agc2/speech_level_estimator.cc
    agc2/speech_probability_buffer.cc
    agc2/vad_wrapper.cc
    agc2/vector_float_frame.cc
    audio_buffer.cc
    audio_processing_builder_impl.cc
    audio_processing_impl.cc
    capture_levels_adjuster/audio_samples_scaler.cc
    capture_levels_adjuster/capture_levels_adjuster.cc
    echo_control_mobile_impl.cc
    echo_detector/circular_buffer.cc
    echo_detector/mean_variance_estimator.cc
    echo_detector/moving_max.cc
    echo_detector/normalized_covariance_estimator.cc
    gain_control_impl.cc
    gain_controller2.cc
    high_pass_filter.cc
    include/aec_dump.cc
    include/audio_frame_proxies.cc
    logging/apm_data_dumper.cc
    ns/fast_math.cc
    ns/histograms.cc
    ns/noise_estimator.cc
    ns/noise_suppressor.cc
    ns/ns_fft.cc
    ns/prior_signal_model.cc
    ns/prior_signal_model_estimator.cc
    ns/quantile_noise_estimator.cc
    ns/signal_model.cc
    ns/signal_model_estimator.cc
    ns/speech_probability_estimator.cc
    ns/suppression_params.cc
    ns/wiener_filter.cc
    residual_echo_detector.cc
    rms_level.cc
    splitting_filter.cc
    three_band_filter_bank.cc
    utility/cascaded_biquad_filter.cc
    utility/delay_estimator.cc
    utility/delay_estimator_wrapper.cc
    utility/pffft_wrapper.cc
    vad/gmm.cc
    vad/pitch_based_vad.cc
    vad/pitch_internal.cc
    vad/pole_zero_filter.cc
    vad/standalone_vad.cc
    vad/vad_audio_proc.cc
    vad/vad_circular_buffer.cc
    vad/voice_activity_detector.cc)
if(arm64)
    list(APPEND apm aecm/aecm_core_neon.cc)
endif()
list(TRANSFORM apm PREPEND modules/audio_processing/)
list(APPEND sources ${apm})
# }}}

if(x86)
    list(APPEND sources ${sse2_sources} ${avx2_sources})
    list(TRANSFORM sse2_sources PREPEND ${w}/)
    list(TRANSFORM avx2_sources PREPEND ${w}/)
    set_source_files_properties(${sse2_sources} PROPERTIES COMPILE_OPTIONS "-msse2")
    set_source_files_properties(${avx2_sources} PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
endif()
list(TRANSFORM sources PREPEND ${w}/)

add_library(webrtc-audio-processing STATIC ${sources} ${absl_sources})
target_include_directories(webrtc-audio-processing PRIVATE ${w} ${ABSL_DIR})
target_compile_definitions(webrtc-audio-processing PRIVATE ${defines})
set_source_files_properties(${w}/third_party/pffft/src/pffft.c PROPERTIES COMPILE_DEFINITIONS _GNU_SOURCE)
# Some of its headers use uint8_t without <cstdint>, which the C++ library of GCC doesn't include for them
target_compile_options(webrtc-audio-processing PRIVATE -w $<$<COMPILE_LANGUAGE:CXX>:-include cstdint>)
