export const analysisRate = 11025;
export const tempoVersion = 5;

const keys = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const profiles = [
    [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88],
    [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17],
];

function spectrumPlan(size) {
    const reverse = new Uint16Array(size);
    const window = new Float64Array(size);
    const cosine = new Float64Array(size / 2);
    const sine = new Float64Array(size / 2);
    const real = new Float64Array(size);
    const imag = new Float64Array(size);
    const spectrum = new Float64Array(size / 2);
    for (let i = 0; i < size; i++) {
        reverse[i] = (reverse[i >> 1] >> 1) | ((i & 1) * (size >> 1));
        window[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (size - 1));
        if (i < size / 2) {
            cosine[i] = Math.cos(2 * Math.PI * i / size);
            sine[i] = -Math.sin(2 * Math.PI * i / size);
        }
    }
    return (signal, offset) => {
        for (let i = 0; i < size; i++) {
            real[reverse[i]] = (signal[offset + i] ?? 0) * window[i] / 32768;
            imag[reverse[i]] = 0;
        }
        for (let step = 2; step <= size; step *= 2) {
            const half = step / 2;
            for (let block = 0; block < size; block += step) {
                for (let index = 0; index < half; index++) {
                    const left = block + index;
                    const right = left + half;
                    const factor = index * size / step;
                    const r = real[right] * cosine[factor] - imag[right] * sine[factor];
                    const j = imag[right] * cosine[factor] + real[right] * sine[factor];
                    real[right] = real[left] - r;
                    imag[right] = imag[left] - j;
                    real[left] += r;
                    imag[left] += j;
                }
            }
        }
        for (let i = 0; i < spectrum.length; i++) spectrum[i] = Math.sqrt(real[i] ** 2 + imag[i] ** 2);
        return spectrum;
    };
}

function peakOffset(left, centre, right) {
    const curve = left - 2 * centre + right;
    return curve < 0 ? Math.max(-0.5, Math.min(0.5, (left - right) / (2 * curve))) : 0;
}

function centredUnit(values) {
    const mean = values.reduce((a, b) => a + b, 0) / values.length;
    const centered = values.map(value => value - mean);
    const norm = Math.hypot(...centered);
    return centered.map(value => norm > 0 ? value / norm : 0);
}

export function detectKey(signal) {
    const size = 8192;
    const spectrum = spectrumPlan(size);
    const resolution = analysisRate / size;
    const chroma = new Float64Array(12);
    const bass = new Float64Array(12);
    const observations = [];
    let tuneCos = 0, tuneSin = 0;

    for (let i = 0; i < signal.length; i += size / 2) {
        const values = spectrum(signal, i);
        const peaks = [];
        let energy = 0;
        for (let bin = Math.ceil(45 / resolution); bin <= 3200 / resolution; bin++) {
            const magnitude = values[bin];
            energy += magnitude * magnitude;
            if (magnitude < 0.06 || magnitude <= values[bin - 1] || magnitude <= values[bin + 1]) continue;
            const delta = peakOffset(Math.log(Math.max(1e-9, values[bin - 1])), Math.log(magnitude), Math.log(Math.max(1e-9, values[bin + 1])));
            const hz = (bin + delta) * resolution;
            const midi = 69 + 12 * Math.log2(hz / 440);
            peaks.push({ hz, midi, magnitude });
        }
        peaks.sort((a, b) => b.magnitude - a.magnitude);
        const strongest = peaks[0]?.magnitude ?? 0;
        const frame = peaks.slice(0, 18).filter(peak => peak.magnitude > Math.max(0.08, strongest * 0.065));
        const tonalEnergy = frame.reduce((sum, peak) => sum + peak.magnitude ** 2, 0);
        if (energy <= 0 || tonalEnergy / energy < 0.12) continue;
        for (const { hz, midi, magnitude } of frame) {
            if (hz < 100 || hz > 2000) continue;
            tuneCos += Math.cos(2 * Math.PI * midi) * magnitude;
            tuneSin += Math.sin(2 * Math.PI * midi) * magnitude;
        }
        if (frame.length) observations.push(frame);
    }
    if (observations.length < 3) return null;

    const tuning = Math.atan2(tuneSin, tuneCos) / (2 * Math.PI);
    for (const frame of observations) {
        const normalizer = Math.pow(frame[0].magnitude, 0.62);
        for (const { hz, midi, magnitude } of frame) {
            const pitch = midi - tuning;
            const nearest = Math.round(pitch);
            const pitchClass = (nearest % 12 + 12) % 12;
            const weight = Math.pow(magnitude, 0.62) / normalizer * Math.max(0.1, 1 - 1.65 * Math.abs(pitch - nearest));
            chroma[pitchClass] += weight * (hz > 1400 ? 0.55 : 1);
            if (hz < 220) bass[pitchClass] += weight;
        }
    }

    const chromaUnit = centredUnit(chroma);
    const bassMaximum = Math.max(...bass);
    let best = null;
    for (let mode = 0; mode < profiles.length; mode++) {
        const profile = centredUnit(profiles[mode]);
        for (let root = 0; root < 12; root++) {
            const correlation = profile.reduce((sum, weight, pitch) => sum + weight * chromaUnit[(pitch + root) % 12], 0);
            const score = correlation + (bassMaximum > 0 ? 0.32 * bass[root] / bassMaximum : 0);
            if (!best || score > best.score) best = { score, correlation, key: `${keys[root]} ${mode === 0 ? 'maj' : 'min'}` };
        }
    }
    return best.correlation >= 0.34 ? best.key : null;
}

function detectTempo(signal) {
    const size = 1024, hop = 128;
    const spectrum = spectrumPlan(size);
    const frames = Math.floor((signal.length - size) / hop) + 1;
    if (frames < 90) return null;

    const previous = new Float64Array(size / 2);
    const low = new Float64Array(frames), broad = new Float64Array(frames);
    for (let frame = 0; frame < frames; frame++) {
        const values = spectrum(signal, frame * hop);
        for (let bin = 4; bin < 400; bin++) {
            const value = Math.log1p(values[bin] * 0.5);
            const change = Math.max(0, value - previous[bin]);
            previous[bin] = value;
            if (bin <= 20) low[frame] += change;
            else broad[frame] += change / Math.sqrt(bin);
        }
    }

    function onsetEnvelope(flux) {
        const prefix = new Float64Array(frames + 1);
        for (let i = 0; i < frames; i++) prefix[i + 1] = prefix[i] + flux[i];
        return flux.map((value, i) => {
            const start = Math.max(1, i - 11);
            const end = Math.min(frames, i + 12);
            return i < 2 ? 0 : Math.max(0, value - (prefix[end] - prefix[start]) / (end - start));
        });
    }
    const bands = [onsetEnvelope(low), onsetEnvelope(broad)];
    if (bands.every(band => band.reduce((a, b) => a + b, 0) < 0.7)) return null;

    const rate = analysisRate / hop;
    const minLag = Math.floor(60 * rate / 240);
    const maxLag = Math.ceil(60 * rate / 45);
    const correlations = bands.map(band => {
        const segmentLength = Math.round(14 * rate);
        const segments = [];
        for (let start = 0; start < frames; start += segmentLength) {
            const end = Math.min(start + segmentLength, frames);
            if (end - start < 90) continue;
            const segment = band.slice(start, end);
            const average = segment.reduce((sum, value) => sum + value, 0) / segment.length;
            if (average < 0.0001) continue;
            segments.push(segment.map(value => value - average));
        }
        return Float64Array.from({ length: 3 * maxLag + 3 }, (_, lag) => {
            let total = 0, count = 0;
            for (const segment of segments) {
                if (segment.length - lag < 40) continue;
                let product = 0, energyA = 0, energyB = 0;
                for (let i = lag; i < segment.length; i++) {
                    const a = segment[i], b = segment[i - lag];
                    product += a * b;
                    energyA += a * a;
                    energyB += b * b;
                }
                if (energyA > 0 && energyB > 0) {
                    total += Math.max(0, product / Math.sqrt(energyA * energyB));
                    count++;
                }
            }
            return count ? total / count : 0;
        });
    });
    const pulses = correlations[0].map((value, lag) => 0.63 * value + 0.37 * correlations[1][lag]);
    function at(position, curve = pulses) {
        const index = Math.round(position);
        if (index < 1 || index + 1 >= curve.length) return 0;
        const distance = position - index;
        const left = curve[index - 1], mid = curve[index], right = curve[index + 1];
        return Math.max(0, mid + distance * (right - left) / 2 + distance ** 2 * (left - 2 * mid + right) / 2);
    }
    let bestScore = 0, bestPeriod = 0;
    for (let lag = minLag; lag <= maxLag; lag++) {
        if (pulses[lag] < pulses[lag - 1] || pulses[lag] <= pulses[lag + 1]) continue;
        const period = lag + peakOffset(pulses[lag - 1], pulses[lag], pulses[lag + 1]);
        const bpm = 60 * rate / period;
        const prior = Math.exp(-0.12 * Math.log2(bpm / 117) ** 2);
        // A strong shorter period is evidence for individual beats rather than a repeating accent pattern.
        const shorterPulse = Math.max(at(period / 2), at(period / 3));
        const score = (at(period) + 0.34 * at(2 * period) + 0.18 * at(3 * period)
            - 0.7 * shorterPulse) * prior;
        if (score > bestScore) {
            bestScore = score;
            bestPeriod = period;
        }
    }
    if (!bestPeriod || at(bestPeriod) < 0.13) return null;

    // A three-subdivision bass pattern can overpower a straight beat spaced two subdivisions apart.
    // Compare the wider-band recurrence at even beat counts that do not coincide with that bass pattern.
    const straightPeriod = bestPeriod * 2 / 3;
    if (straightPeriod >= 60 * rate / 240) {
        const broad = correlations[1];
        const straight = Math.min(at(straightPeriod, broad), at(2 * straightPeriod, broad), at(4 * straightPeriod, broad));
        if (straight >= Math.max(0.30, 0.72 * at(bestPeriod, broad)) && at(straightPeriod) >= 0.18)
            bestPeriod = straightPeriod;
    }

    // Fit the period to the positions of several autocorrelation peaks.
    let numerator = 0, denominator = 0;
    for (let beat = 1; beat <= 3; beat++) {
        const expected = Math.round(beat * bestPeriod);
        let peak = expected;
        for (let i = expected - 2; i <= expected + 2; i++)
            if (pulses[i] > pulses[peak]) peak = i;
        const weight = pulses[peak];
        if (weight < 0.10 || peak + 1 >= pulses.length) continue;
        const refined = peak + peakOffset(pulses[peak - 1], weight, pulses[peak + 1]);
        numerator += weight * beat * refined;
        denominator += weight * beat * beat;
    }
    return Math.round(60 * rate / (denominator ? numerator / denominator : bestPeriod));
}

export function analyzeAudio(pcm) {
    return { key: detectKey(pcm), bpm: detectTempo(pcm) };
}
