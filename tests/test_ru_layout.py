"""Russian messages that run over a window are split at a sentence end or
before a thought in brackets (tools/ru_layout.py), never mid-sentence, and
the layout follows vm_wait_text(): 242 px lines, advance x 0.55, 3 lines."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from ru_layout import layout, page_breaks, LINES

adv = {ord(' '): 12, ord('?'): 12}
for c in 'абвгдеёжзийклмнопрстуфхцчшщъыьэюяАБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯ':
    adv[ord(c)] = 20          # 11 px after scaling: 22 letters a line
for c in '.,!()':
    adv[ord(c)] = 12
    adv[0xE000 + ord(c)] = 8  # the Russian font's own punctuation wins

assert layout('аааа бббб', adv) == [['аааа бббб']]
assert layout('аааа\nбббб', adv) == [['аааа', 'бббб']]
assert layout('аааа\fбббб', adv) == [['аааа'], ['бббб']]
# 4 px for "!" (0xE021 -> 8 * 0.55), not 6 for the game's own glyph
assert layout('а' * 21 + '!!', adv) == [['а' * 21 + '!!']]

short = 'Все хорошо. (Наверное.)'
assert page_breaks(short, adv) == short

sentence = ' '.join(['слово'] * 6)
long_text = sentence + '. Вторая фраза тут.\n(И мысль в скобках, длинная очень.)'
fixed = page_breaks(long_text, adv)
pages = layout(fixed, adv)
assert '\f(' in fixed, fixed                       # the thought gets its window
assert all(len(p) <= LINES for p in pages)

no_brackets = ' '.join(['слово'] * 12) + '. ' + ' '.join(['ещё'] * 6) + '. Конец.'
fixed = page_breaks(no_brackets, adv)
assert fixed.count('\f') == 1 and fixed.split('\f')[0].endswith('.'), fixed
assert page_breaks('КОНЦОВКА 1/7: ' + no_brackets, adv) == 'КОНЦОВКА 1/7: ' + no_brackets
print('PASS: Russian windows split at a sentence end or before brackets, layout as vm_wait_text()')
