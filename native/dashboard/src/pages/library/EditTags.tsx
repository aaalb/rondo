// Edit details: a song's cover, title, artists (one a line: the song is listed under each), album, album
// artist, genre, year, track and disc, read from its file and saved back into it. An empty field keeps
// what the file has: the tags can be changed here, not taken away. Edit album does the cover, the album
// artist and the year of all an album's songs at once; renumber() its track numbers after a drag.
import { createSignal, onCleanup, Show } from 'solid-js';
import { api, get, isPairing, reason } from '../../lib/api';
import { fileName } from '../../lib/format';
import { t } from '../../lib/i18n';
import { coverFrom, pickPicture } from '../../lib/picture';
import { Art, artUrl } from '../../ui/art';
import { Icon } from '../../ui/icons';
import { Note } from '../../ui/kit';
import { openSheet } from '../../ui/sheet';
import { toast } from '../../ui/toast';
import { updateSong, type Song } from './state';

type Tags = {
  title: string; artists: string[]; album: string; albumArtist: string; genre: string;
  year: number; track: number; disc: number; canWrite: boolean;
};

type Field = 'title' | 'album' | 'albumArtist' | 'genre' | 'year' | 'track' | 'disc';

const putTags = (body: Record<string, unknown>) => api<Song>('PUT', '/api/library/tags', body, { timeout: 60000 });
const putCover = (path: string, picture: Blob) => api<Song>('PUT', `/api/library/cover?path=${encodeURIComponent(path)}`, picture, { timeout: 60000 });

// the cover to save: the one chosen (shown at once), or the song's own until then
function useCover(onErr: (why: string) => void) {
  const [picture, setPicture] = createSignal<Blob | null>(null);
  const [preview, setPreview] = createSignal<string | null>(null);
  const choose = async () => {
    const file = await pickPicture();
    if (!file) return;
    const blob = await coverFrom(file);
    if (!blob) { onErr(t('library.edit.notAPicture')); return; }
    if (preview()) URL.revokeObjectURL(preview()!);
    setPicture(blob);
    setPreview(URL.createObjectURL(blob));
  };
  onCleanup(() => { if (preview()) URL.revokeObjectURL(preview()!); });
  return { picture, preview, choose };
}

function CoverPick(props: { url: string | null; preview: string | null; onChoose: () => void }) {
  return (
    <div class="edit-cover">
      <Show when={props.preview} fallback={<Art url={props.url} glyph="note" />}>
        <span class="art"><img class="ok" src={props.preview!} alt="" /></span>
      </Show>
      <div>
        <button class="btn btn-sm" type="button" onClick={props.onChoose}><Icon name="upload" /><span>{t('library.edit.choosePicture')}</span></button>
        <p class="field-hint">{props.preview ? t('library.edit.pictureChosen') : t('library.edit.pictureHint')}</p>
      </div>
    </div>
  );
}

export function editTagsSheet(it: Song, back: () => void) {
  const name = it.title || fileName(it.path);
  const [tags, setTags] = createSignal<Tags | null>(null);
  const [loadErr, setLoadErr] = createSignal('');
  const [vals, setVals] = createSignal<Record<Field, string>>({ title: '', album: '', albumArtist: '', genre: '', year: '', track: '', disc: '' });
  const [artists, setArtists] = createSignal('');
  const [err, setErr] = createSignal('');
  const [busy, setBusy] = createSignal(false);
  let cover!: ReturnType<typeof useCover>;

  get<Tags>(`/api/library/tags?path=${encodeURIComponent(it.path)}`).then((tg) => {
    setTags(tg);
    const n = (v: number) => (v > 0 ? String(v) : '');
    setVals({ title: tg.title, album: tg.album, albumArtist: tg.albumArtist, genre: tg.genre, year: n(tg.year), track: n(tg.track), disc: n(tg.disc) });
    setArtists(tg.artists.join('\n'));
  }).catch((e) => { if (!isPairing(e)) setLoadErr(reason(e)); });

  const set = (f: Field, v: string) => { setVals({ ...vals(), [f]: v }); setErr(''); };
  const num = (f: Field) => { const n = parseInt(vals()[f], 10); return Number.isFinite(n) && n > 0 ? n : 0; };

  const save = async (close: () => void) => {
    setBusy(true);
    const v = vals();
    try {
      let song = await putTags({
        path: it.path, title: v.title, album: v.album, albumArtist: v.albumArtist, genre: v.genre,
        artists: artists().split('\n').map((a) => a.trim()).filter(Boolean),
        year: num('year'), track: num('track'), disc: num('disc'),
      });
      const picture = cover.picture();
      if (picture) song = await putCover(it.path, picture);
      updateSong(song);
      close();
      toast(t('library.edit.saved', { name: song?.title || name }));
    } catch (e) {
      setBusy(false);
      if (!isPairing(e)) setErr(t('common.notSaved', { reason: reason(e) }));
    }
  };

  const text = (f: Field, label: string, id: string) => (
    <div class="edit-field">
      <label class="field-label" for={id}>{label}</label>
      <input type="text" id={id} value={vals()[f]} autocomplete="off" onInput={(e) => set(f, e.currentTarget.value)} />
    </div>
  );
  const number = (f: Field, label: string, id: string, max: number) => (
    <div class="edit-field">
      <label class="field-label" for={id}>{label}</label>
      <input type="number" id={id} min="1" max={max} step="1" inputmode="numeric" value={vals()[f]} onInput={(e) => set(f, e.currentTarget.value)} />
    </div>
  );

  openSheet((close) => {
    cover = useCover(setErr);
    return (
      <>
        <h2>{t('library.edit.title')}</h2>
        <p>{name}</p>
        <Show when={tags()} fallback={
          <Show when={loadErr()} fallback={<p>{t('library.edit.reading')}</p>}>
            <Note icon="alert" class="err">{t('library.edit.cantRead', { reason: loadErr() })}</Note>
            <div class="sheet-actions"><button class="btn" type="button" data-autofocus onClick={back}>{t('common.cancel')}</button></div>
          </Show>
        }>
          <Show when={tags()!.canWrite} fallback={
            <>
              <Note icon="alert">{t('library.edit.cantWrite')}</Note>
              <div class="sheet-actions"><button class="btn" type="button" data-autofocus onClick={back}>{t('common.cancel')}</button></div>
            </>
          }>
            <form class="edit-tags" onSubmit={(e) => { e.preventDefault(); if (!busy()) void save(close); }}>
              <CoverPick url={it.art ? artUrl(it.path, 240, it.modified) : null} preview={cover.preview()} onChoose={() => void cover.choose()} />
              {text('title', t('library.sort.title'), 'etTitle')}
              <div class="edit-field">
                <label class="field-label" for="etArtists">{t('library.edit.artists')}</label>
                <textarea id="etArtists" rows={Math.max(2, artists().split('\n').length)} value={artists()} autocomplete="off"
                  onInput={(e) => { setArtists(e.currentTarget.value); setErr(''); }} />
                <p class="field-hint">{t('library.edit.artistsHint')}</p>
              </div>
              {text('album', t('library.sort.album'), 'etAlbum')}
              {text('albumArtist', t('library.sort.albumArtist'), 'etAlbumArtist')}
              {text('genre', t('library.sort.genre'), 'etGenre')}
              <div class="edit-nums">
                {number('year', t('library.sort.year'), 'etYear', 9999)}
                {number('track', t('library.details.track'), 'etTrack', 999)}
                {number('disc', t('library.details.disc'), 'etDisc', 99)}
              </div>
              <p class="field-hint">{t('library.edit.emptyKeeps')}</p>
              <Show when={err()}><Note icon="alert" class="err">{err()}</Note></Show>
              <div class="sheet-actions">
                <button class="btn" type="button" onClick={back}>{t('common.cancel')}</button>
                <button class="btn btn-primary" type="submit" disabled={busy()}>{busy() ? t('library.edit.saving') : t('common.save')}</button>
              </div>
            </form>
          </Show>
        </Show>
      </>
    );
  });
}

export type AlbumToEdit = { name: string; artist?: string; year: number; songs: Song[]; cover: string };

// Edit album: its cover, album artist and year, saved into every one of its songs
export function editAlbumSheet(a: AlbumToEdit) {
  const [artist, setArtist] = createSignal(a.artist || '');
  const [year, setYear] = createSignal(a.year ? String(a.year) : '');
  const [err, setErr] = createSignal('');
  const [done, setDone] = createSignal<number | null>(null);  // songs saved so far, while saving
  const coverSong = a.songs.find((s) => s.path === a.cover);
  let cover!: ReturnType<typeof useCover>;

  const save = async (close: () => void) => {
    const who = artist().trim(), y = parseInt(year(), 10) > 0 ? parseInt(year(), 10) : 0;
    const picture = cover.picture();
    const tagsChange = (s: Song) => (!!who && who !== (s.albumArtist || '')) || (!!y && y !== (s.year || 0));
    if (!picture && !a.songs.some(tagsChange)) { close(); return; }
    setDone(0);
    let failed = 0, why = '';
    for (const s of a.songs) {
      try {
        let song: Song | null = null;
        if (tagsChange(s)) song = await putTags({ path: s.path, albumArtist: who, year: y });
        if (picture) song = await putCover(s.path, picture);
        if (song) updateSong(song);
      } catch (e) {
        if (isPairing(e)) return;
        failed++, why = reason(e);
      }
      setDone((n) => (n ?? 0) + 1);
    }
    if (failed) { setDone(null); setErr(t('library.edit.albumSomeFailed', { count: failed, reason: why })); return; }
    close();
    toast(t('library.edit.albumSaved', { name: a.name }));
  };

  openSheet((close) => {
    cover = useCover(setErr);
    return (
      <>
        <h2>{t('library.edit.albumTitle')}</h2>
        <p>{t('library.edit.albumText', { name: a.name, count: a.songs.length })}</p>
        <form class="edit-tags" onSubmit={(e) => { e.preventDefault(); if (done() === null) void save(close); }}>
          <CoverPick url={coverSong?.art ? artUrl(a.cover, 240, coverSong.modified) : null} preview={cover.preview()} onChoose={() => void cover.choose()} />
          <div class="edit-field">
            <label class="field-label" for="eaArtist">{t('library.sort.albumArtist')}</label>
            <input type="text" id="eaArtist" value={artist()} autocomplete="off" onInput={(e) => { setArtist(e.currentTarget.value); setErr(''); }} />
          </div>
          <div class="edit-nums">
            <div class="edit-field">
              <label class="field-label" for="eaYear">{t('library.sort.year')}</label>
              <input type="number" id="eaYear" min="1" max="9999" step="1" inputmode="numeric" value={year()} onInput={(e) => { setYear(e.currentTarget.value); setErr(''); }} />
            </div>
          </div>
          <p class="field-hint">{t('library.edit.albumHint')}</p>
          <Show when={err()}><Note icon="alert" class="err">{err()}</Note></Show>
          <div class="sheet-actions">
            <button class="btn" type="button" onClick={close}>{t('common.cancel')}</button>
            <button class="btn btn-primary" type="submit" disabled={done() !== null}>
              {done() !== null ? t('library.edit.savingSongs', { n: String(Math.min(done()! + 1, a.songs.length)), total: String(a.songs.length) }) : t('common.save')}
            </button>
          </div>
        </form>
      </>
    );
  });
}

// the songs of an album numbered as they're now ordered: 1, 2, 3… (again from 1 on each disc); only
// those whose number changed are saved
export async function renumber(order: Song[], movedPath: string): Promise<boolean> {
  const discs = new Set(order.map((s) => s.disc || 0));
  const at = order.findIndex((s) => s.path === movedPath);
  // with several discs, the song moved goes on the disc of the one it now follows (or precedes)
  const movedDisc = discs.size > 1 ? ((order[at - 1] ?? order[at + 1])?.disc || 0) : order[at]?.disc || 0;
  const counts = new Map<number, number>();
  const changes: { s: Song; track: number; disc: number }[] = [];
  for (const s of order) {
    const d = s.path === movedPath ? movedDisc : s.disc || 0;
    const n = (counts.get(d) || 0) + 1;
    counts.set(d, n);
    if (n !== (s.track || 0) || d !== (s.disc || 0)) changes.push({ s, track: n, disc: d });
  }
  // the page shows the new order at once; the files follow one by one
  for (const c of changes) updateSong({ ...c.s, track: c.track, disc: c.disc });
  let failed = 0, why = '';
  for (const c of changes) {
    try { updateSong(await putTags({ path: c.s.path, track: c.track, disc: c.disc })); }
    catch (e) { if (isPairing(e)) return false; failed++, why = reason(e); }
  }
  if (failed) toast(t('library.edit.numbersFailed', { count: failed, reason: why }), 'err');
  return !failed;
}
