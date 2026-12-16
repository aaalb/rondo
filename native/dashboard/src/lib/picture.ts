// A picture chosen from this computer or phone for a cover: made 1000 px at most on its longer side and
// a JPEG, so it goes over the Rondo's Wi-Fi quickly and fits in the song's file
const MAX = 1000;

export function pickPicture(): Promise<File | null> {
  return new Promise((done) => {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = 'image/jpeg,image/png,image/webp';
    input.onchange = () => done(input.files?.[0] ?? null);
    input.addEventListener('cancel', () => done(null));
    input.click();
  });
}

// null: the browser couldn't read it as a picture
export async function coverFrom(file: File): Promise<Blob | null> {
  let bmp: ImageBitmap;
  try { bmp = await createImageBitmap(file); } catch { return null; }
  const k = Math.min(1, MAX / Math.max(bmp.width, bmp.height));
  const w = Math.max(1, Math.round(bmp.width * k)), h = Math.max(1, Math.round(bmp.height * k));
  const canvas = document.createElement('canvas');
  canvas.width = w, canvas.height = h;
  const g = canvas.getContext('2d');
  if (!g) return null;
  g.fillStyle = '#000';  // a PNG's transparency on black, as a JPEG has none
  g.fillRect(0, 0, w, h);
  g.drawImage(bmp, 0, 0, w, h);
  bmp.close();
  return new Promise((done) => canvas.toBlob((b) => done(b), 'image/jpeg', 0.9));
}
