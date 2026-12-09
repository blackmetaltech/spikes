// "Populations" chapter (P1): analysis of population activity. Plain data in, plain data out: no NEST, deterministic (no random numbers inside),
// each function is tested against a synthetic signal with a known answer (engine/tests/analysis_populations_test.cpp).
//   population_rate()             spike times -> mean rate per neuron (Hz) in fixed bins
//   welch_spectrum()              Welch power spectral density of a population rate (Hann window, mean removed), peak_frequency(), band_power()
//   bandpass_zero_phase(), analytic_phase()   offline, FFT-based, zero phase lag; the engine's lfp_proxy output is the causal version of the same idea
//   spike_phase_histogram()       phase of the rhythm at each spike, a histogram of it, the phase-locking value and a Rayleigh p
//   shuffle_corrected_correlogram()  cross-correlogram of two cells or pools over trials, minus the shift predictor (the stimulus-locked part)
//   pool_ramp(), commit_time()    slope of a pool's rate over a window, and the first time it holds above a bound
#pragma once
#include <vector>

namespace spike::populations
{

/// Mean rate per neuron (Hz) in bins of `bin_ms` from t0_ms to t1_ms: (t1 - t0) / bin values (the last partial bin is dropped). Spikes outside the window are ignored.
std::vector< double > population_rate( const std::vector< double >& spike_times_ms, int n_neurons, double t0_ms, double t1_ms, double bin_ms );

struct Spectrum
{
  std::vector< double > freq_hz;   // 0, df, 2 df, ... fs / 2
  std::vector< double > power;     // one-sided power spectral density, unit^2 / Hz; sum(power) * df_hz = variance of the signal
  double df_hz = 0;
  int n_segments = 0;              // how many windows were averaged (0: the signal is shorter than one segment, power is empty)
};
/// Welch's method: segments of `segment_len` samples (rounded down to a power of two), 50 % overlap, Hann window, each segment's mean removed.
Spectrum welch_spectrum( const std::vector< double >& x, double fs_hz, int segment_len );
/// Frequency (Hz) of the largest value of the spectrum in [lo_hz, hi_hz] (0 when the band holds no bin).
double peak_frequency( const Spectrum& s, double lo_hz, double hi_hz );
/// Integral of the power spectral density over [lo_hz, hi_hz] (unit^2).
double band_power( const Spectrum& s, double lo_hz, double hi_hz );

/// Zero-phase band-pass: the part of x between lo_hz and hi_hz, by FFT (the signal is zero-padded to a power of two; the first and last few cycles carry edge effects).
std::vector< double > bandpass_zero_phase( const std::vector< double >& x, double fs_hz, double lo_hz, double hi_hz );
/// Instantaneous phase (radians, -pi..pi, 0 at a positive peak) of the band-passed signal, from its analytic signal (zero lag). Same length as x.
std::vector< double > analytic_phase( const std::vector< double >& x, double fs_hz, double lo_hz, double hi_hz );

struct PhaseHistogram
{
  std::vector< double > counts;    // spikes per phase bin, bins from -pi to pi
  int n = 0;                       // spikes that fell inside the phase series
  double plv = 0;                  // phase-locking value: length of the mean of exp(i phase) over spikes, 0 (no locking) to 1 (all at one phase)
  double mean_phase = 0;           // radians, -pi..pi: where the spikes sit (0 = peak of the rhythm)
  double rayleigh_p = 1;           // probability of a plv at least this large from n spikes at random phases (Rayleigh test, Zar's correction); 1 when n < 2
};
/// `phase`: the rhythm's phase (radians) sampled every `dt_ms` starting at `t0_ms`. A spike takes the phase of the nearest earlier sample.
PhaseHistogram spike_phase_histogram( const std::vector< double >& spike_times_ms, const std::vector< double >& phase, double t0_ms, double dt_ms, int n_bins );

struct Correlogram
{
  std::vector< double > lag_ms;    // bin centres, -max_lag .. +max_lag; lag > 0: the second train fires after the first
  std::vector< double > raw;       // coincidences per trial per bin
  std::vector< double > predictor; // the same count with trial i of the first train against trial j != i of the second (the shift predictor): chance and stimulus-locked rate
  std::vector< double > corrected; // raw - predictor
  double bin_ms = 0;
  int n_trials = 0;
};
/// Both lists hold one spike-time vector per trial (times in ms from the start of the trial, 0..trial_ms). Needs at least two trials for a predictor (with one, predictor and corrected are 0 and 1 trial).
Correlogram shuffle_corrected_correlogram( const std::vector< std::vector< double > >& a, const std::vector< std::vector< double > >& b, double max_lag_ms, double bin_ms );

struct Ramp
{
  double slope_hz_per_s = 0;       // least-squares slope of the rate over the window
  double intercept_hz = 0;         // fitted rate at the window start
  double r2 = 0;                   // fraction of the variance the line explains (0 for a flat signal)
  int n = 0;                       // samples used
};
/// `rate` is sampled every `dt_ms` from time 0; the window is [from_ms, to_ms).
Ramp pool_ramp( const std::vector< double >& rate, double dt_ms, double from_ms, double to_ms );
/// First time (ms) from which `rate` stays at or above `bound` for at least `hold_ms`; -1 when it never does. The time is that of the first sample of the run.
double commit_time( const std::vector< double >& rate, double dt_ms, double bound, double hold_ms );

} // namespace spike::populations
