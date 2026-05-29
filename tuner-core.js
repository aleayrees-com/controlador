(function initTunerCore(root, factory) {
  const api = factory();

  if (typeof module === 'object' && module.exports) {
    module.exports = api;
  }

  root.StomperAyresTunerCore = api;
}(typeof globalThis !== 'undefined' ? globalThis : this, function createTunerCore() {
  const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  const DEFAULT_A4 = 440;
  const IN_TUNE_CENTS = 5;
  const DEFAULT_MIN_FREQUENCY = 25;
  const DEFAULT_MAX_FREQUENCY = 1400;
  const DEFAULT_RMS_THRESHOLD = 0.006;
  const DEFAULT_CLARITY_THRESHOLD = 0.42;
  const DEFAULT_YIN_THRESHOLD = 0.12;
  const DEFAULT_ANALYSIS_SIZE = 8192;

  function isFinitePositiveNumber(value) {
    return typeof value === 'number' && Number.isFinite(value) && value > 0;
  }

  function frequencyToNote(frequency, concertA = DEFAULT_A4) {
    if (!isFinitePositiveNumber(frequency) || !isFinitePositiveNumber(concertA)) {
      return null;
    }

    const midi = Math.round(12 * Math.log2(frequency / concertA) + 69);
    const noteIndex = ((midi % 12) + 12) % 12;
    const octave = Math.floor(midi / 12) - 1;
    const targetFrequency = concertA * (2 ** ((midi - 69) / 12));
    const cents = Math.round(1200 * Math.log2(frequency / targetFrequency));
    const absCents = Math.abs(cents);

    return {
      name: NOTE_NAMES[noteIndex],
      octave,
      label: `${NOTE_NAMES[noteIndex]}${octave}`,
      midi,
      frequency,
      targetFrequency,
      cents,
      absCents,
      direction: cents === 0 ? 'center' : cents > 0 ? 'sharp' : 'flat',
      inTune: absCents <= IN_TUNE_CENTS,
    };
  }

  function calculateRms(buffer) {
    let sum = 0;
    for (let i = 0; i < buffer.length; i += 1) {
      sum += buffer[i] * buffer[i];
    }
    return Math.sqrt(sum / buffer.length);
  }

  function normalizedCorrelation(buffer, lag, limit) {
    let sum = 0;
    let sumA = 0;
    let sumB = 0;

    for (let i = 0; i < limit; i += 1) {
      const a = buffer[i];
      const b = buffer[i + lag];
      sum += a * b;
      sumA += a * a;
      sumB += b * b;
    }

    const denominator = Math.sqrt(sumA * sumB);
    return denominator > 0 ? sum / denominator : 0;
  }

  function interpolateLag(correlations, lag) {
    const left = correlations.get(lag - 1);
    const center = correlations.get(lag);
    const right = correlations.get(lag + 1);

    if (!Number.isFinite(left) || !Number.isFinite(center) || !Number.isFinite(right)) {
      return lag;
    }

    const denominator = left - 2 * center + right;
    if (Math.abs(denominator) < 0.000001) {
      return lag;
    }

    return lag + ((left - right) / (2 * denominator));
  }

  function parabolicInterpolate(values, index, maxIndex) {
    const left = index > 1 ? values[index - 1] : values[index];
    const center = values[index];
    const right = index + 1 <= maxIndex ? values[index + 1] : values[index];
    const denominator = left - (2 * center) + right;

    if (!Number.isFinite(left) || !Number.isFinite(center) || !Number.isFinite(right) || Math.abs(denominator) < 0.000000000001) {
      return index;
    }

    return index + ((left - right) / (2 * denominator));
  }

  function calculateYinCandidate(buffer, sampleRate, options) {
    const minFrequency = options.minFrequency || DEFAULT_MIN_FREQUENCY;
    const maxFrequency = options.maxFrequency || DEFAULT_MAX_FREQUENCY;
    const yinThreshold = options.yinThreshold || DEFAULT_YIN_THRESHOLD;
    const analysisSize = Math.min(buffer.length, options.analysisSize || DEFAULT_ANALYSIS_SIZE);
    const minLag = Math.max(2, Math.floor(sampleRate / maxFrequency));
    const maxLag = Math.min(buffer.length - 2, analysisSize - 2, Math.ceil(sampleRate / minFrequency));

    if (maxLag <= minLag) {
      return null;
    }

    const differences = new Float64Array(maxLag + 1);
    for (let lag = 1; lag <= maxLag; lag += 1) {
      let sum = 0;
      const limit = analysisSize - lag;

      for (let i = 0; i < limit; i += 1) {
        const delta = buffer[i] - buffer[i + lag];
        sum += delta * delta;
      }

      differences[lag] = sum;
    }

    const normalized = new Float64Array(maxLag + 1);
    normalized[0] = 1;
    let runningSum = 0;
    for (let lag = 1; lag <= maxLag; lag += 1) {
      runningSum += differences[lag];
      normalized[lag] = runningSum > 0 ? (differences[lag] * lag) / runningSum : 1;
    }

    let selectedLag = -1;
    for (let lag = minLag; lag <= maxLag; lag += 1) {
      if (normalized[lag] < yinThreshold) {
        while (lag + 1 <= maxLag && normalized[lag + 1] < normalized[lag]) {
          lag += 1;
        }
        selectedLag = lag;
        break;
      }
    }

    if (selectedLag < 0) {
      let bestValue = Number.POSITIVE_INFINITY;
      for (let lag = minLag; lag <= maxLag; lag += 1) {
        if (normalized[lag] < bestValue) {
          bestValue = normalized[lag];
          selectedLag = lag;
        }
      }
    }

    const refinedLag = parabolicInterpolate(normalized, selectedLag, maxLag);
    const frequency = sampleRate / refinedLag;

    if (!isFinitePositiveNumber(frequency)) {
      return null;
    }

    const confidence = Math.max(0, Math.min(1, 1 - normalized[selectedLag]));
    return {
      frequency,
      clarity: confidence,
      confidence,
      lag: refinedLag,
      method: 'yin',
    };
  }

  function detectPitch(buffer, sampleRate, options = {}) {
    if (!buffer || !buffer.length || !isFinitePositiveNumber(sampleRate)) {
      return null;
    }

    const minFrequency = options.minFrequency || DEFAULT_MIN_FREQUENCY;
    const maxFrequency = options.maxFrequency || DEFAULT_MAX_FREQUENCY;
    const rmsThreshold = options.rmsThreshold || DEFAULT_RMS_THRESHOLD;
    const clarityThreshold = options.clarityThreshold || DEFAULT_CLARITY_THRESHOLD;
    const rms = calculateRms(buffer);

    if (rms < rmsThreshold) {
      return null;
    }

    const candidate = calculateYinCandidate(buffer, sampleRate, {
      minFrequency,
      maxFrequency,
      analysisSize: options.analysisSize,
      yinThreshold: options.yinThreshold,
    });

    if (!candidate || candidate.confidence < clarityThreshold) {
      return null;
    }

    return {
      frequency: candidate.frequency,
      clarity: candidate.clarity,
      confidence: candidate.confidence,
      rms,
      method: candidate.method,
    };
  }

  function getTunerState(buffer, sampleRate, options = {}) {
    const pitch = detectPitch(buffer, sampleRate, options);

    if (!pitch) {
      return {
        active: false,
        frequency: null,
        clarity: 0,
        rms: 0,
        note: null,
      };
    }

    return {
      active: true,
      frequency: pitch.frequency,
      clarity: pitch.clarity,
      confidence: pitch.confidence,
      rms: pitch.rms,
      note: frequencyToNote(pitch.frequency, options.concertA || DEFAULT_A4),
    };
  }

  return {
    DEFAULT_A4,
    DEFAULT_MIN_FREQUENCY,
    DEFAULT_MAX_FREQUENCY,
    DEFAULT_RMS_THRESHOLD,
    DEFAULT_CLARITY_THRESHOLD,
    DEFAULT_YIN_THRESHOLD,
    DEFAULT_ANALYSIS_SIZE,
    IN_TUNE_CENTS,
    NOTE_NAMES,
    detectPitch,
    frequencyToNote,
    getTunerState,
  };
}));
