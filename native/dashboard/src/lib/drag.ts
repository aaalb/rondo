// Dragging a row to another place in its list (an album's songs, a playlist's): rows marked data-sort,
// the pointer pressed on one's handle; the others make room as it passes them, and onDrop gets where it
// went (nothing when it went back where it was).
export function dragRow(e: PointerEvent, onDrop: (from: number, to: number) => void) {
  const handle = e.currentTarget as HTMLElement;
  const row = handle.closest<HTMLElement>('[data-sort]');
  const list = row?.parentElement;
  if (!row || !list || e.button !== 0) return;
  e.preventDefault();
  const rows = [...list.querySelectorAll<HTMLElement>(':scope > [data-sort]')];
  const from = rows.indexOf(row);
  const boxes = rows.map((r) => r.getBoundingClientRect());
  const size = boxes[from]!.height, y0 = e.clientY, scroll0 = window.scrollY;
  let to = from;
  row.classList.add('is-dragged');
  handle.setPointerCapture(e.pointerId);
  const move = (ev: PointerEvent) => {
    const dy = ev.clientY - y0 + (window.scrollY - scroll0);
    row.style.transform = `translateY(${dy}px)`;
    const mid = boxes[from]!.top + size / 2 + dy;
    to = from;
    for (let i = 0; i < boxes.length; i++) {
      const c = boxes[i]!.top + boxes[i]!.height / 2;
      if (i < from && mid < c) { to = i; break; }
      if (i > from && mid > c) to = i;
    }
    rows.forEach((r, i) => {
      if (i === from) return;
      const by = from < to && i > from && i <= to ? -size : from > to && i < from && i >= to ? size : 0;
      r.style.transform = by ? `translateY(${by}px)` : '';
    });
    // near the window's edge: it scrolls
    if (ev.clientY < 60) window.scrollBy(0, -12);
    else if (ev.clientY > window.innerHeight - 60) window.scrollBy(0, 12);
  };
  const end = () => {
    handle.removeEventListener('pointermove', move);
    handle.removeEventListener('pointerup', end);
    handle.removeEventListener('pointercancel', end);
    rows.forEach((r) => (r.style.transform = ''));
    row.classList.remove('is-dragged');
    if (to !== from) onDrop(from, to);
  };
  handle.addEventListener('pointermove', move);
  handle.addEventListener('pointerup', end);
  handle.addEventListener('pointercancel', end);
}

// an array with one element moved
export function moved<T>(all: T[], from: number, to: number): T[] {
  const out = all.slice();
  const [x] = out.splice(from, 1);
  out.splice(to, 0, x!);
  return out;
}
