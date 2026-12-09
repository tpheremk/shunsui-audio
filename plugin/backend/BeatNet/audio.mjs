import { readFile } from 'node:fs/promises';
import Soxr from './soxr-resampler.cjs';

function readFloatWav(wav) {
    if (wav.toString('ascii', 0, 4) !== 'RIFF' || wav.toString('ascii', 8, 12) !== 'WAVE')
        throw new Error('Expected a RIFF WAV from FFmpeg');

    let channels = 0, rate = 0;
    for (let cursor = 12; cursor + 8 <= wav.length;) {
        const type = wav.toString('ascii', cursor, cursor + 4);
        const size = wav.readUInt32LE(cursor + 4);
        const start = cursor + 8;
        if (start + size > wav.length) break;

        if (type === 'fmt ' && size >= 16) {
            channels = wav.readUInt16LE(start + 2);
            rate = wav.readUInt32LE(start + 4);
            if (wav.readUInt16LE(start + 14) !== 32) break;
        }
        if (type === 'data' && channels > 0 && rate > 0) {
            const mono = new Float32Array(Math.floor(size / (4 * channels)));
            let offset = start;
            for (let frame = 0; frame < mono.length; ++frame) {
                let sum = 0;
                for (let channel = 0; channel < channels; ++channel, offset += 4)
                    sum = Math.fround(sum + wav.readFloatLE(offset));
                mono[frame] = sum / channels;
            }
            return { mono, rate };
        }
        cursor = start + size + (size & 1);
    }
    throw new Error('Missing float PCM data');
}

export async function prepareAudio(wav, targetRate) {
    const { mono, rate } = readFloatWav(wav);
    if (rate === targetRate || mono.length === 0) return mono;

    // Float32, mono, SoXR HQ: the defaults used by BeatNet's librosa loader.
    const converter = new Soxr.default(1, rate, targetRate);
    const wasmBinary = await readFile(new URL('./soxr_wasm.wasm', import.meta.url));
    await converter.init(undefined, { wasmBinary });
    const input = new Uint8Array(mono.buffer);
    const output = new Float32Array(Math.ceil(mono.length * targetRate / rate));
    const bytes = new Uint8Array(output.buffer);
    const blockSize = 65536 * Float32Array.BYTES_PER_ELEMENT;
    let written = 0;
    for (let offset = 0; offset < input.length; offset += blockSize) {
        const block = converter.processChunk(input.subarray(offset, offset + blockSize));
        bytes.set(block, written);
        written += block.length;
    }
    bytes.set(converter.processChunk(null), written);
    return output;
}
