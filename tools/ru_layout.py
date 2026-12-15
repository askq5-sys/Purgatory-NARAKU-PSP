"""Russian message layout, as runtime/vm_text.inc lays a message out.

vm_wait_text() wraps a message at spaces into lines of MESSAGE_BOX_W - 18
pixels (glyph advance x 0.55) and opens a new window every three lines; in
Russian a newline starts a line and a form feed (\\f) a new window. When a
long message ran over, the last word or two ended up alone in the next
window. page_breaks() puts a form feed at a sentence end or before a thought
in brackets instead (at a comma when the sentence has no other place), so
each window reads as a whole.
"""
import re
import struct

LINE_WIDTH = 260 - 18
LINES = 3
SCALE = 0.55
_ESCAPE = re.compile(r'\\\^|\\[cC]\[\d+\]')


def font_advances(font_map: bytes) -> dict:
    """Code point -> advance (pixels) from a font_map.bin."""
    return {struct.unpack_from('<I', font_map, i)[0]: font_map[i + 7]
            for i in range(12, len(font_map), 8)}


def glyph_width(adv: dict, ch: str) -> int:
    cp = ord(ch)
    if cp == 0x1F:
        cp = 0x20
    if 0x20 < cp < 0x7F and cp + 0xE000 in adv:   # font_find_glyph() in Russian
        cp += 0xE000
    a = adv.get(cp, adv.get(ord('?'), 10))
    return int(a * SCALE)


def word_width(adv: dict, word: str) -> int:
    return sum(glyph_width(adv, c) for c in _ESCAPE.sub('', word))


def layout(text: str, adv: dict) -> list:
    """Windows of lines, as vm_wait_text() makes them."""
    pages, lines, words, width = [], [], [], 0
    space = glyph_width(adv, ' ')
    for token in re.split(r'([ \n\r\t\f]+)', text):
        if not token:
            continue
        if re.fullmatch(r'[ \n\r\t\f]+', token):
            if '\f' in token and (words or lines):
                lines.append(' '.join(words)); pages.append(lines); lines, words, width = [], [], 0
            elif '\n' in token and width:
                lines.append(' '.join(words)); words, width = [], 0
                if len(lines) == LINES:
                    pages.append(lines); lines = []
            continue
        w = word_width(adv, token)
        if width and width + space + w > LINE_WIDTH:
            lines.append(' '.join(words)); words, width = [], 0
            if len(lines) == LINES:
                pages.append(lines); lines = []
        if width:
            width += space
        words.append(token); width += w
    if words:
        lines.append(' '.join(words))
    if lines:
        pages.append(lines)
    return pages


def _line_count(text: str, adv: dict) -> int:
    pages = layout(text, adv)
    return (len(pages) - 1) * LINES + len(pages[-1]) if pages else 0


def _split(segment: str, adv: dict) -> str:
    if _line_count(segment, adv) <= LINES:
        return segment
    best = None
    for m in re.finditer(r'[ \n]+', segment):
        before, after = segment[:m.start()], segment[m.end():]
        if not before or not after:
            continue
        end = _ESCAPE.sub('', before)[-1]
        bracket = _ESCAPE.sub('', after)[:1] == '('
        sentence = bracket or end in '.!?…)♪'
        if not (sentence or end in ',;:'):
            continue
        if _line_count(before, adv) > LINES:
            break
        # a thought in brackets starts its own window; otherwise the
        # latest sentence end that still fits, or else the latest comma
        rank = (sentence, bracket, '\n' in m.group(), m.start())
        if best is None or rank > best[0]:
            best = (rank, before, after)
    if not best:
        return segment
    return best[1] + '\f' + _split(best[2], adv)


def page_breaks(text: str, adv: dict) -> str:
    """text with a form feed where a window would otherwise run over."""
    if text.startswith('КОНЦОВКА '):
        return text
    return '\f'.join(_split(seg, adv) for seg in text.split('\f'))
