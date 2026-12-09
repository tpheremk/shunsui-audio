import FFT from './fft.cjs';
import * as ort from './ort.wasm.min.mjs';
import { readFile } from 'node:fs/promises';
import { prepareAudio } from './audio.mjs';

const root = new URL('./', import.meta.url);
const sampleRate = 22050;
const frameSize = 1411;
const hop = 441;

function spectrum() {
    // Bluestein's algorithm keeps the original 1411-sample window and frequency grid.
    const size = 4096;
    const fft = new FFT(size);
    const chirp = new Float64Array(frameSize * 2);
    const window = new Float64Array(frameSize);
    const kernel = new Float64Array(size * 2);
    for (let i = 0; i < frameSize; ++i) {
        const angle = Math.PI * ((i * i) % (2 * frameSize)) / frameSize;
        const re = Math.cos(angle), im = Math.sin(angle);
        chirp[2*i] = re;
        chirp[2*i+1] = -im;
        window[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / (frameSize - 1));
        kernel[2*i] = re;
        kernel[2*i+1] = im;
        if (i > 0) {
            kernel[2*(size-i)] = re;
            kernel[2*(size-i)+1] = im;
        }
    }

    const kernelFFT = new Float64Array(size * 2);
    const time = new Float64Array(size * 2);
    const bins = new Float64Array(size * 2);
    const magnitudes = new Float32Array(Math.floor(frameSize / 2));
    fft.transform(kernelFFT, kernel);
    return (audio, offset) => {
        for (let i = 0; i < frameSize; ++i) {
            const sample = (audio[offset+i] ?? 0) * window[i];
            time[2*i] = sample * chirp[2*i];
            time[2*i+1] = sample * chirp[2*i+1];
        }
        time.fill(0, frameSize * 2);
        fft.transform(bins, time);
        for (let i = 0; i < bins.length; i += 2) {
            const re = bins[i], im = bins[i+1];
            bins[i] = re * kernelFFT[i] - im * kernelFFT[i+1];
            bins[i+1] = re * kernelFFT[i+1] + im * kernelFFT[i];
        }
        fft.inverseTransform(time, bins);
        // The final chirp has unit magnitude.
        for (let i = 0; i < magnitudes.length; ++i) magnitudes[i] = Math.hypot(time[2*i], time[2*i+1]);
        return magnitudes;
    };
}

export function features(audio, filters, difference) {
    const bands = filters.length;
    const frames = Math.ceil(audio.length / hop);
    const width = bands * 2;
    const values = new Float32Array(frames * width);
    const magnitudes = spectrum();
    for (let frame = 0; frame < frames; ++frame) {
        const bins = magnitudes(audio, frame * hop - Math.floor(frameSize / 2));
        for (let band = 0; band < bands; ++band) {
            let energy = 0;
            for (const [bin, weight] of filters[band]) energy += bins[bin] * weight;
            const index = frame * width + band;
            values[index] = Math.log10(1 + energy);
            if (frame >= difference)
                values[index + bands] = Math.max(0, values[index] - values[index - difference * width]);
        }
    }
    return values;
}

function trackMeter(meter, densities, frames) {
    const { states, weights, offsets, observations } = meter;
    const count = observations.length;
    let previous = new Float64Array(count).fill(-Math.log(count));
    let current = new Float64Array(count);
    // Record predecessors only where multiple transitions are possible.
    const slots = new Int16Array(count).fill(-1);
    let choices = 0;
    for (let state = 0; state < count; ++state)
        if (offsets[state + 1] - offsets[state] > 1) slots[state] = choices++;
    const backtrack = new Uint16Array(frames * choices);

    for (let frame = 0; frame < frames; ++frame) {
        const pointer = frame * choices;
        const density = frame * 3;
        for (let state = 0; state < count; ++state) {
            let best = -Infinity, origin = 0;
            for (let i = offsets[state]; i < offsets[state+1]; ++i) {
                const score = previous[states[i]] + weights[i];
                if (score > best) {
                    best = score;
                    origin = states[i];
                }
            }
            current[state] = best + densities[density + observations[state]];
            if (slots[state] >= 0) backtrack[pointer + slots[state]] = origin;
        }
        const recycled = previous;
        previous = current;
        current = recycled;
    }

    let state = 0;
    for (let i = 1; i < count; ++i) if (previous[i] > previous[state]) state = i;
    const score = previous[state], beatRange = new Uint8Array(frames);
    for (let frame = frames-1; frame >= 0; --frame) {
        beatRange[frame] = observations[state] > 0;
        state = slots[state] < 0 ? states[offsets[state]] : backtrack[frame * choices + slots[state]];
    }
    return { score, beatRange };
}

function median(values) {
    const sorted = values.slice().sort((a, b) => a - b);
    const middle = Math.floor(sorted.length / 2);
    return (sorted[middle] + sorted[Math.floor((sorted.length - 1) / 2)]) / 2;
}

function steadyBeatPeriod(intervals, reference) {
    const periods = new Map([[8, []], [24, []]]);
    // Measure stable runs across several beats to average frame rounding and off-grid hits.
    const sums = [0];
    let run = 0;
    for (const interval of intervals) {
        sums.push(sums.at(-1) + interval);
        run = Math.abs(interval / reference - 1) < 0.14 ? run + 1 : 0;
        for (const [beats, spans] of periods)
            if (run >= beats) spans.push((sums.at(-1) - sums.at(-1 - beats)) / beats);
    }

    for (const beats of [24, 8]) {
        const spans = periods.get(beats);
        if (spans.length >= Math.max(4, intervals.length * 0.1)) return median(spans);
    }
    return null;
}

function tempo(activations, meters) {
    let first = 0, last = activations.length / 2;
    const peak = frame => Math.max(activations[2*frame], activations[2*frame+1]);
    while (first < last && peak(first) <= 0.05) ++first;
    while (last > first && peak(last-1) <= 0.05) --last;
    const frames = last - first;
    if (frames < 50) return null;

    const densities = new Float64Array(frames * 3);
    for (let i = 0; i < frames; ++i) {
        const beat = activations[(first+i)*2], downbeat = activations[(first+i)*2+1];
        densities[3*i] = Math.log(Math.max(Number.EPSILON, 1-beat-downbeat) / 15);
        densities[3*i+1] = Math.log(beat);
        densities[3*i+2] = Math.log(downbeat);
    }

    let best;
    for (const meter of meters) {
        const candidate = trackMeter(meter, densities, frames);
        if (!best || candidate.score > best.score) best = candidate;
    }

    const intervals = [];
    let lastBeat = -1;
    for (let i = 0; i < frames;) {
        if (!best.beatRange[i]) {
            ++i;
            continue;
        }
        let beat = i++;
        while (i < frames && best.beatRange[i]) {
            if (peak(first+i) > peak(first+beat)) beat = i;
            ++i;
        }
        if (lastBeat >= 0) intervals.push(beat - lastBeat);
        lastBeat = beat;
    }

    if (intervals.length < 4) return null;
    const reference = median(intervals);
    const regular = intervals.filter(interval => Math.abs(interval / reference - 1) < 0.07);
    if (regular.length < Math.max(4, intervals.length * 0.4)) return null;
    const period = steadyBeatPeriod(intervals, reference) ?? regular.reduce((sum, interval) => sum + interval, 0) / regular.length;
    return 60 * sampleRate / hop / period;
}

export async function estimateTempo(audio) {
    if (audio.length < sampleRate || !audio.some(sample => Math.abs(sample) >= 0.0001)) return null;
    const data = JSON.parse(await readFile(new URL('beatnet-data.json', root), 'utf8'));
    const input = features(audio, data.filters, data.difference);
    ort.env.wasm.numThreads = 1;
    ort.env.wasm.wasmPaths = { mjs: new URL('ort-wasm-simd-threaded.mjs', root).href,
                             wasm: new URL('ort-wasm-simd-threaded.wasm', root).href };
    const model = await readFile(new URL('beatnet.onnx', root));
    const session = await ort.InferenceSession.create(model, { executionProviders: ['wasm'] });
    try {
        const output = await session.run({ features: new ort.Tensor('float32', input, [1, input.length / 272, 272]) });
        return tempo(output.activations.data, data.meters);
    } finally {
        await session.release();
    }
}

export async function estimateWavTempo(wav) {
    return estimateTempo(await prepareAudio(wav, sampleRate));
}
