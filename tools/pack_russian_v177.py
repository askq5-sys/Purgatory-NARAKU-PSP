import os as _os, sys as _sys
_sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..', 'tests'))
from source_util import main_source
"""Package Russian text and append Cyrillic glyphs without changing old glyphs."""
import json,re,struct
from pathlib import Path
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
import ru_layout
from PIL import Image,ImageDraw,ImageFont
R=Path(__file__).resolve().parents[1]
def clean(s):
 s=re.sub(r'\\[fF][sS]\[\d+\]|\\[iI]\[\d+\]','',s)
 for c in ('.','|','!','>','<'):s=s.replace('\\'+c,'')
 return s

def pack():
 table=json.loads((R/'tools/ru_dictionary.json').read_text())
 table={k:clean(v)for k,v in table.items()}
 # Keep item emphasis in translated prose; single inventory labels remain plain.
 def colors(s):
  if '\\c['in s or len(s.split())<=2:return s
  for pat,color in [(r'(?i)\bзелён(?:ый|ого|ым|ом) ключ(?:а|ом|е)?\b',3),(r'(?i)\bкрасн(?:ый|ого|ым|ом) ключ(?:а|ом|е)?\b',18),(r'(?i)\bзолот(?:ой|ого|ым|ом) ключ(?:а|ом|е)?\b',14)]:
   s=re.sub(pat,lambda m:'\\c['+str(color)+']'+m.group()+'\\c[0]',s)
  return s
 table={k:colors(v)for k,v in table.items()}
 # A note sign follows the word before it without a space, so it never
 # starts a line on its own.
 table={k:v.replace(' \u266a','\u266a').replace('\x1f\u266a','\u266a')for k,v in table.items()}
 old=(R/'assets/font_map.bin').read_bytes();recs=[old[i:i+8]for i in range(12,len(old),8)];recs=[r for r in recs if r[4]!=7];have={struct.unpack_from('<I',r)[0]for r in recs}
 ui=main_source(R)
 chars={ord(c)for v in table.values()for c in v}|{ord(c)for c in ui if '\u0400'<=c<='\u052f'}
 missing=sorted(chars-have-{9,10,12,13});print('Additional glyphs',len(missing))
 assert len(missing)<=21*18
 # Page 7 is reserved for the additive Russian alphabet.
 # The letters are drawn with NARAKU_RU_FONT when it is set: the Russian fan
 # translation of the PC game ships Palatino Linotype (its fonts folder),
 # proportional and narrower than the monospaced default, so more of a line
 # fits. Its size is NARAKU_RU_FONT_SIZE (20 by default).
 canvas=Image.new('L',(512,512));draw=ImageDraw.Draw(canvas)
 custom=_os.environ.get('NARAKU_RU_FONT')
 font=ImageFont.truetype(custom,int(_os.environ.get('NARAKU_RU_FONT_SIZE','20'))) if custom else ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf',18)
 # With the custom font, Russian text also gets its own ASCII punctuation,
 # digits and Latin letters at U+E021..U+E07E (cp + 0xE000): the game's
 # ASCII glyphs are monospaced 12 px, which left a gap before "!" or ","
 # after a narrow Russian letter. font_find_glyph() picks them in Russian.
 if custom:missing=missing+list(range(0xE021,0xE07F))
 assert len(missing)<=21*18
 for slot,cp in enumerate(missing):
  ch=chr(cp-0xE000) if cp>=0xE000 else chr(cp)
  x=(slot%21)*24;y=(slot//21)*28
  if custom:
   adv=min(24,max(6,int(font.getlength(ch)+1.5)))
   # on the baseline of the Latin glyphs (row 20 of the cell)
   draw.text((x,y+20),ch,font=font,fill=255,anchor='ls')
  else:
   adv=min(24,max(12,int(font.getlength(chr(cp))+1)))
   # 4 pixels down: the baseline of the Latin glyphs (row 20 of the cell),
   # so digits and punctuation sit on the same line as Russian letters.
   draw.text((x,y+4),chr(cp),font=font,fill=255)
  recs.append(struct.pack('<IBHB',cp,7,slot,adv))
 recs.sort(key=lambda r:struct.unpack_from('<I',r)[0]);header=bytearray(old[:12]);struct.pack_into('<H',header,4,len(recs));header[6]=8
 (R/'assets/font_map.bin').write_bytes(header+b''.join(recs));(R/'assets/font_page7.t8').write_bytes(canvas.tobytes())
 # A message that runs over a window gets its next window at a sentence end
 # or before a thought in brackets, not wherever the last word fell
 # (tools/ru_layout.py, measured with these glyphs).
 adv=ru_layout.font_advances(bytes(header+b''.join(recs)))
 table={k:ru_layout.page_breaks(v,adv)for k,v in table.items()}
 keys=sorted(table,key=lambda k:k.encode());h=bytearray(b'NR77'+struct.pack('<I',len(keys))+bytes(len(keys)*12));blob=bytearray()
 for i,k in enumerate(keys):
  ko=len(h)+len(blob);blob+=k.encode()+b'\0';vo=len(h)+len(blob);t=table[k].encode();blob+=t+b'\0';struct.pack_into('<III',h,8+i*12,ko,vo,len(t))
 (R/'assets/russian177.bin').write_bytes(h+blob)
 # (The Russian controls card is gone with the controls sign: Map002 asks
 # whether to open Options > Controls instead.)
 print('Russian dictionary:',len(keys),'entries,',len(h+blob),'bytes')
if __name__=='__main__':pack()
