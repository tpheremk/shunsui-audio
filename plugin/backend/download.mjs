import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { appendFileSync, constants, copyFileSync, existsSync, linkSync, mkdirSync, readFileSync, renameSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { basename, dirname, extname, join, resolve } from 'node:path';
import { createInterface } from 'node:readline';
import { analysisRate, analyzeAudio, detectKey, tempoVersion } from './analysis.mjs';

const [mode, input, work, outputDirectory, ytDlp, ffmpeg, cacheDirectory] = process.argv.slice(2);
const state = {};
const downloaderOptions = ['--ignore-config', '--no-warnings', '--no-colors', '--encoding', 'utf-8'];

class AudioError extends Error {
    constructor(messageId, detail = '') {
        super(detail || messageId);
        this.messageId = messageId;
        this.detail = detail;
    }
}

function update(phase, messageId, fields = {}) {
    Object.assign(state, fields, { phase, messageId });
    const { platform, title, artist, wav, progress, key, bpm, detail, mediaUrl } = state;
    try {
        appendFileSync(join(work, 'progress.jsonl'), JSON.stringify({ phase, messageId, platform, title, artist, wav, progress, key, bpm, detail, mediaUrl }) + '\n', 'utf8');
    } catch (error) {
        if (!['EBUSY', 'EACCES', 'EPERM'].includes(error.code)) throw error;
    }
}

function cachePath(link) {
    const key = createHash('sha256').update(link.url.href).digest('hex');
    return join(cacheDirectory, `${key}.json`);
}

function readCache(link) {
    if (!cacheDirectory) return null;
    try {
        const entry = JSON.parse(readFileSync(cachePath(link), 'utf8'));
        if (dirname(resolve(entry.wav)).toLowerCase() !== resolve(outputDirectory).toLowerCase()) return null;
        const file = statSync(entry.wav);
        return file.isFile() && file.size === entry.size ? entry : null;
    } catch { return null; }
}

function saveCache(link) {
    if (!cacheDirectory) return;
    const file = cachePath(link);
    const temporary = `${file}.${basename(work)}.tmp`;
    try {
        mkdirSync(cacheDirectory, { recursive: true });
        writeFileSync(temporary, JSON.stringify({ ...state, size: statSync(state.wav).size }), 'utf8');
        renameSync(temporary, file);
    } catch {
        try { rmSync(temporary, { force: true }); } catch { /* Cache is optional. */ }
    }
}

function detect(value) {
    let url;
    try { url = new URL(value.trim()); } catch {
        throw new AudioError('invalidUrl');
    }
    if (!['https:', 'http:'].includes(url.protocol) || url.username || url.password || url.port) {
        throw new AudioError('invalidProtocol');
    }

    const host = url.hostname.toLowerCase();
    const canonicalHost = host.replace(/^(www|m|music)\./, '');
    const parts = url.pathname.split('/').filter(Boolean);
    url.protocol = 'https:';
    url.hash = '';

    if (['youtube.com', 'youtu.be'].includes(canonicalHost)) {
        const [kind, nested] = parts;
        const id = canonicalHost === 'youtu.be' ? kind : kind === 'watch' ? url.searchParams.get('v')
            : ['shorts', 'live', 'embed', 'v'].includes(kind) ? nested : '';
        if (!/^[\w-]{11}$/.test(id ?? '')) throw new AudioError('youtubeLink');
        return { platform: 'YouTube', url: new URL(`https://www.youtube.com/watch?v=${id}`) };
    }
    if (canonicalHost === 'soundcloud.com' || host === 'on.soundcloud.com') {
        if (host !== 'on.soundcloud.com' && (parts.length < 2 || parts[1] === 'sets')) {
            throw new AudioError('soundcloudLink');
        }
        url.search = '';
        return { platform: 'SoundCloud', url };
    }
    if (canonicalHost === 'tiktok.com' || ['vm.tiktok.com', 'vt.tiktok.com'].includes(host)) {
        if (canonicalHost === 'tiktok.com' && !(parts[0]?.startsWith('@') && parts[1] === 'video' && /^\d+$/.test(parts[2] ?? '')) && parts[0] !== 't') {
            throw new AudioError('tiktokLink');
        }
        url.search = '';
        return { platform: 'TikTok', url };
    }
    if (['open.spotify.com', 'spotify.link', 'spoti.fi', 'spotify.app.link'].includes(host)) {
        const id = url.pathname.match(/^\/(?:intl-[a-z-]+\/)?track\/([a-z0-9]{22})\/?$/i)?.[1];
        if (host === 'open.spotify.com' && !id) throw new AudioError('spotifyLink');
        return { platform: 'Spotify', url: id ? new URL(`https://open.spotify.com/track/${id}`) : url, id };
    }
    if (['music.apple.com', 'itunes.apple.com'].includes(host)) {
        const [country, type] = parts;
        const id = url.searchParams.get('i') ?? (type === 'song' ? parts.at(-1) : '');
        if (!/^[a-z]{2}$/i.test(country ?? '') || !/^\d+$/.test(id)) {
            throw new AudioError('appleLink');
        }
        return { platform: 'Apple Music', url: new URL(`https://music.apple.com/${country}/song/${id}`), id, country };
    }
    throw new AudioError('unknownPlatform');
}

function fetchPage(url, options = {}) {
    return fetch(url, { signal: AbortSignal.timeout(12000), ...options });
}

function isoDuration(value) {
    const parts = value?.match(/^PT(?:(\d+)H)?(?:(\d+)M)?(?:(\d+(?:\.\d+)?)S)?$/);
    return parts ? Number(parts[1] ?? 0) * 3600 + Number(parts[2] ?? 0) * 60 + Number(parts[3] ?? 0) : NaN;
}

function htmlText(value) {
    const entities = { amp: '&', lt: '<', gt: '>', apos: "'", quot: '"', nbsp: ' ' };
    return (value ?? '').replace(/&(#x[\da-f]+|#\d+|[a-z]+);/gi, (whole, entity) => {
        if (!entity.startsWith('#')) return entities[entity] ?? whole;
        const hexadecimal = entity[1].toLowerCase() === 'x';
        const code = parseInt(entity.slice(hexadecimal ? 2 : 1), hexadecimal ? 16 : 10);
        return code <= 0x10ffff ? String.fromCodePoint(code) : whole;
    }).trim();
}

function metaTags(html) {
    const values = new Map();
    for (const tag of html.matchAll(/<meta\b[^>]*>/gi)) {
        const attrs = Object.fromEntries([...tag[0].matchAll(/([\w:-]+)=["']([^"']*)["']/g)].map(([, key, value]) => [key, htmlText(value)]));
        const key = attrs.property ?? attrs.name;
        if (key && attrs.content) values.set(key, [...(values.get(key) ?? []), attrs.content]);
    }
    return values;
}

async function spotifyMetadata(link) {
    for (let redirects = 0; !link.id && redirects < 5; redirects++) {
        const response = await fetchPage(link.url, { redirect: 'manual' });
        const location = response.headers.get('location');
        await response.body?.cancel();
        if (!location) break;
        const destination = detect(new URL(location, link.url).href);
        if (destination.platform !== 'Spotify') break;
        link = destination;
    }
    if (!link.id) throw new AudioError('spotifyShortLink');

    const page = await fetchPage(link.url);
    if (!page.ok) throw new AudioError('spotifyUnavailable');
    const tags = metaTags(await page.text());
    const title = tags.get('og:title')?.[0];
    const artist = tags.get('music:musician_description')?.join(', ');
    if (!title || !artist) throw new AudioError('spotifyMetadata');
    const duration = Number(tags.get('music:duration')?.[0]);
    return { title, artist, duration, sourceUrl: link.url.href };
}

async function appleMetadata(link) {
    const lookup = new URL('https://itunes.apple.com/lookup');
    lookup.search = new URLSearchParams({ id: link.id, country: link.country });
    const response = await fetchPage(lookup, { signal: AbortSignal.timeout(3500) }).catch(() => null);
    const data = response?.ok ? await response.json().catch(() => null) : null;
    const track = data?.results?.find(item => String(item.trackId) === link.id);
    if (track?.trackName && track.artistName) {
        return { title: track.trackName, artist: track.artistName, duration: track.trackTimeMillis / 1000, sourceUrl: link.url.href };
    }

    const page = await fetchPage(link.url);
    if (!page.ok) throw new AudioError('appleUnavailable');
    const html = await page.text();
    for (const script of html.matchAll(/<script\b[^>]*type=["']application\/ld\+json["'][^>]*>(.*?)<\/script>/gs)) {
        try {
            const data = JSON.parse(script[1]);
            const song = data['@type'] === 'MusicRecording' ? data : data.audio;
            const artists = [song?.byArtist].flat().map(item => item?.name).filter(Boolean);
            if (song?.name && artists.length) {
                return { title: song.name, artist: artists.join(', '), duration: isoDuration(song.duration), sourceUrl: link.url.href };
            }
        } catch { /* Continue with the next metadata block. */ }
    }
    const tags = metaTags(html);
    const heading = tags.get('og:title')?.[0] ?? '';
    const match = heading.match(/^(.*?)\s+(?:-\s+Song(?: with Lyrics)? by|par|by|de)\s+(.*?)\s*(?:-|sur|on|en)\s*Apple\s*Music$/i);
    const title = tags.get('apple:title')?.[0] || match?.[1];
    const artist = tags.get('apple:artist')?.[0] || tags.get('music:musician_description')?.join(', ') || match?.[2];
    if (!title || !artist) throw new AudioError('appleMetadata');
    return { title, artist, duration: isoDuration(tags.get('music:song:duration')?.[0]), sourceUrl: link.url.href };
}

function run(executable, args, timeout, onLine = () => {}) {
    return new Promise((resolve, reject) => {
        const child = spawn(executable, args, { windowsHide: true, cwd: work, stdio: ['ignore', 'pipe', 'pipe'] });
        const timer = setTimeout(() => child.kill(), timeout);
        let stderr = '';
        child.stderr.setEncoding('utf8');
        child.stderr.on('data', chunk => { stderr = (stderr + chunk).slice(-6000); });
        createInterface({ input: child.stdout }).on('line', line => {
            try { onLine(line); } catch (error) {
                child.kill();
                reject(error);
            }
        });
        child.on('error', error => {
            clearTimeout(timer);
            reject(new AudioError('toolStartError', `${basename(executable)} (${error.code ?? 'unknown error'})`));
        });
        child.on('close', (code, signal) => {
            clearTimeout(timer);
            if (code === 0) return resolve();
            const detail = stderr.trim().split(/\r?\n/).findLast(line => /ERROR:|Error |Invalid|403|429/i.test(line)) ?? stderr.trim().split(/\r?\n/).at(-1);
            reject(new AudioError(signal ? 'timeout' : 'toolError', detail || basename(executable)));
        });
    });
}

async function beatNetBpm(input) {
    try {
        const { estimateWavTempo } = await import('./BeatNet/engine.mjs');
        const pcm = join(work, 'beatnet.wav');
        await run(ffmpeg, ['-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe', '-i', input, '-t', '240',
            '-map', '0:a:0', '-vn', '-c:a', 'pcm_f32le', '-f', 'wav', pcm], 25000);
        const bpm = await estimateWavTempo(readFileSync(pcm));
        return bpm >= 45 && bpm <= 240 ? bpm : null;
    } catch {
        return null;
    }
}

function normalize(value) {
    return String(value ?? '').normalize('NFKD').toLowerCase().replace(/\p{M}/gu, '')
        .replace(/[’']/g, '').replace(/[^\p{L}\p{N}]+/gu, ' ').trim();
}

function containsWords(value, phrase) {
    return phrase !== '' && ` ${value} `.includes(` ${phrase} `);
}

function scoreResult(candidate, track) {
    if (!/^[\w-]{11}$/.test(candidate.id ?? '')) return -1;
    const title = normalize(track.title);
    const videoTitle = normalize(candidate.title);
    if (!containsWords(videoTitle, title)) return -1;

    const channel = normalize(candidate.channel);
    const channelArtist = channel.replace(/\s*(?:\btopic|\bvevo|\bofficial|\bofficiel)$/, '');
    const artistNames = [track.artist, ...track.artist.split(/\s*,\s*|\s+feat\.?\s+|\s+&\s+/i)].map(normalize);
    const hasArtistChannel = artistNames.includes(channelArtist) && channelArtist !== '';
    const extraTitle = videoTitle.replace(title, ' ');
    const hasArtistTitle = containsWords(extraTitle, artistNames[0]) || containsWords(extraTitle, artistNames[1]);
    if (!hasArtistChannel && !(hasArtistTitle && candidate.channel_is_verified)) return -1;

    const alternate = /\b(cover|karaoke|remix|mashup|live|slowed|sped up|nightcore|reverb|instrumental[e]?|acoustic|acoustique|reaction|remaster(?:ed)?|type beat)\b/g;
    const original = `${title} ${normalize(track.artist)}`;
    if ([...extraTitle.matchAll(alternate)].some(([modifier]) => !containsWords(original, modifier))) return -1;

    if (!Number.isFinite(candidate.duration) || candidate.duration <= 0) return -1;
    const difference = Number.isFinite(track.duration) && track.duration > 0 ? Math.abs(track.duration - candidate.duration) : 0;
    const tolerance = Math.max(7, Math.min(18, track.duration * 0.06));
    if (difference > tolerance) return -1;

    return (hasArtistChannel ? 35 : 15) + (channel.endsWith(' topic') ? 30 : 0)
        + (candidate.channel_is_verified ? 10 : 0) + (title === videoTitle ? 12 : 0) - difference;
}

async function fastSearch(query) {
    const search = new URL('https://www.youtube.com/results');
    search.searchParams.set('search_query', query);
    const response = await fetchPage(search, { signal: AbortSignal.timeout(4500) });
    if (!response.ok) return [];
    const html = await response.text();
    const initialData = html.match(/\bytInitialData\s*=\s*(\{.+?\})\s*;\s*<\/script>/s)?.[1];
    if (!initialData) return [];

    const videos = [];
    const readText = field => field?.simpleText ?? field?.runs?.map(run => run.text).join('') ?? '';
    function collect(value) {
        if (!value || typeof value !== 'object' || videos.length >= 12) return;
        const video = value.videoRenderer;
        if (!video) {
            Object.values(value).forEach(collect);
            return;
        }
        const duration = readText(video.lengthText);
        videos.push({
            id: video.videoId,
            title: readText(video.title),
            channel: readText(video.ownerText),
            duration: /^\d+(?::\d+)+$/.test(duration) ? duration.split(':').reduce((seconds, part) => seconds * 60 + Number(part), 0) : 0,
            channel_is_verified: video.ownerBadges?.some(badge => badge.metadataBadgeRenderer?.style?.startsWith('BADGE_STYLE_TYPE_VERIFIED')),
        });
    }
    collect(JSON.parse(initialData).contents);
    return videos;
}

async function findSources(track) {
    const query = `${track.artist} ${track.title}`;
    const rank = candidates => candidates.map(candidate => ({ id: candidate.id, score: scoreResult(candidate, track) }))
        .filter(candidate => candidate.score >= 0).sort((a, b) => b.score - a.score);
    let matches = rank(await fastSearch(query).catch(() => []));
    if (!matches.length) {
        const candidates = [];
        await run(ytDlp, [...downloaderOptions, '--flat-playlist', '--socket-timeout', '8', '--retries', '1',
            '--dump-json', '--', `ytsearch10:${query}`], 18000, line => candidates.push(JSON.parse(line)));
        matches = rank(candidates);
    }
    if (!matches.length) throw new AudioError('noMatchingSource');
    return [...new Set(matches.map(candidate => candidate.id))].slice(0, 2);
}

async function download(link, useCatalogueMetadata = false) {
    let mediaPath = '';
    let lastPercent = -1;
    const args = [...downloaderOptions, '--no-playlist', '--playlist-items', '1', '--no-simulate', '--newline',
        '--socket-timeout', '12', '--retries', '2', '--extractor-retries', '1',
        '--fragment-retries', '2', '--concurrent-fragments', '4', '--max-filesize', '512M',
        '--no-live-from-start', '--match-filter', '!is_live & !is_upcoming',
        '--ffmpeg-location', ffmpeg, '--js-runtimes', `node:${process.execPath}`,
        '--format', 'bestaudio[audio_channels<=?2]/bestaudio/best', '--output', 'media-%(id)s.%(ext)s', '--progress', '--progress-delta', '0.5',
        '--progress-template', 'download:PROGRESS %(progress._percent_str)s',
        '--print', 'before_dl:META %(title)j\t%(artist,uploader,channel,creator)j',
        '--print', 'after_move:FILE %(filepath)j', '--', link.url.href];

    await run(ytDlp, args, 240000, line => {
        if (line.startsWith('META ')) {
            const [title, artist] = line.slice(5).split('\t').map(part => part === 'NA' ? '' : JSON.parse(part));
            update('downloading', 'downloading', useCatalogueMetadata ? {} : { title: title || 'Audio', artist });
        } else if (line.startsWith('PROGRESS ')) {
            const percent = Math.floor(parseFloat(line.slice(9)));
            if (Number.isFinite(percent) && percent !== lastPercent) {
                lastPercent = percent;
                update('downloading', 'downloading', { progress: percent });
            }
        } else if (line.startsWith('FILE ')) {
            mediaPath = join(work, basename(JSON.parse(line.slice(5))));
        }
    });
    if (!mediaPath || !existsSync(mediaPath)) throw new AudioError('noAudio');
    return mediaPath;
}

function fileTitle(value) {
    const clean = value.replace(/[<>:"/\\|?*\p{Cc}]/gu, '_').trim().replace(/[. ]+$/, '');
    const safe = /^(con|prn|aux|nul|com[0-9¹²³]|lpt[0-9¹²³])(?:\.|$)/i.test(clean) ? `_${clean}` : clean;
    return Array.from(safe || 'Audio').slice(0, 100).join('').replace(/[. ]+$/, '');
}

async function exportWav(inputFile) {
    update('converting', 'converting');
    const tempWav = join(work, 'export.wav');
    await run(ffmpeg, ['-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe', '-i', inputFile,
        '-map', '0:a:0', '-ac', '2', '-c:a', 'pcm_s24le', '-map_metadata', '-1', '-f', 'wav', tempWav], 90000);
    if (statSync(tempWav).size <= 68) throw new AudioError('emptyAudio');
    mkdirSync(outputDirectory, { recursive: true });
    const name = fileTitle(state.title);
    for (let index = 1; index < 10000; index++) {
        const target = join(outputDirectory, `${name}${index === 1 ? '' : ` (${index})`}.wav`);
        try {
            try {
                linkSync(tempWav, target);
            } catch (error) {
                if (!['EXDEV', 'EPERM', 'ENOSYS', 'ENOTSUP'].includes(error.code)) throw error;
                copyFileSync(tempWav, target, constants.COPYFILE_EXCL);
            }
            update('ready', state.mediaUrl ? 'youtubeSource' : '', { wav: target });
            return;
        } catch (error) {
            if (error.code !== 'EEXIST') throw error;
        }
    }
    throw new AudioError('fileNameError');
}

async function main() {
    if (mode === 'analyze') {
        if (!existsSync(input)) throw new AudioError('wavMissing');
        if (!existsSync(ffmpeg)) throw new AudioError('ffmpegMissing');
        update('analyzing', 'analyzing');
        const pcmPath = join(work, 'analysis.pcm');
        const [, tempo] = await Promise.all([
            run(ffmpeg, ['-v', 'error', '-nostdin', '-protocol_whitelist', 'file,pipe', '-i', input, '-t', '240',
                '-map', '0:a:0', '-vn', '-ac', '1', '-ar', String(analysisRate), '-f', 's16le', pcmPath], 25000),
            beatNetBpm(input),
        ]);
        const bytes = readFileSync(pcmPath);
        const pcm = new Int16Array(bytes.buffer, bytes.byteOffset, Math.floor(bytes.length / 2));
        const analysis = tempo === null ? analyzeAudio(pcm) : { key: detectKey(pcm), bpm: Math.round(tempo) };
        if (cacheDirectory && dirname(resolve(input)) === resolve(outputDirectory)) {
            const folder = join(cacheDirectory, 'Analysis');
            const target = join(folder, basename(input) + '.json');
            const temporary = target + '.' + basename(work) + '.tmp';
            try {
                mkdirSync(folder, { recursive: true });
                writeFileSync(temporary, JSON.stringify({ ...analysis, tempoVersion, tempoEngine: tempo === null ? 'shunsui' : 'beatnet',
                    bpmExact: tempo,
                    size: statSync(input).size }), 'utf8');
                renameSync(temporary, target);
            } catch {
                try { rmSync(temporary, { force: true }); } catch { /* The analysis result is still available. */ }
            }
        }
        update('analyzed', '', analysis);
        return;
    }
    if (mode === 'file') {
        if (!existsSync(ffmpeg)) throw new AudioError('ffmpegMissing');
        const title = basename(input, extname(input));
        update('converting', 'converting', { platform: 'localFile', title });
        await exportWav(input);
        return;
    }

    const link = detect(input);
    const cached = readCache(link);
    if (cached) {
        update('ready', cached.mediaUrl ? 'youtubeSource' : '', cached);
        return;
    }

    update('resolving', 'resolving', { platform: link.platform, sourceUrl: link.url.href });
    if (!existsSync(ffmpeg)) throw new AudioError('ffmpegMissing');
    if (!existsSync(ytDlp)) throw new AudioError('downloaderMissing');
    let mediaPath;
    if (link.platform === 'Spotify' || link.platform === 'Apple Music') {
        const metadata = await (link.platform === 'Spotify' ? spotifyMetadata(link) : appleMetadata(link));
        update('searching', 'searching', metadata);
        let lastError;
        for (const id of await findSources(metadata)) {
            const source = detect(`https://www.youtube.com/watch?v=${id}`);
            update('downloading', 'downloading', { mediaUrl: source.url.href, progress: undefined });
            try {
                mediaPath = await download(source, true);
                break;
            } catch (error) { lastError = error; }
        }
        if (!mediaPath) throw lastError;
    } else {
        mediaPath = await download(link);
    }
    await exportWav(mediaPath);
    saveCache(link);
}

try {
    await main();
} catch (error) {
    const detail = error.detail || error.cause?.code || '';
    update('error', error.messageId ?? (mode === 'analyze' ? 'analysisError' : 'engineError'), { detail: detail.slice(0, 480) });
    process.exitCode = 1;
}

// FL Studio reads only the journal while this process is running. Publish the outcome once.
const result = JSON.stringify(state);
try {
    writeFileSync(join(work, 'status.json'), result, { encoding: 'utf8', flag: 'wx' });
} catch {
    process.stderr.write(`SHUNSUI_RESULT ${result}\n`);
}
