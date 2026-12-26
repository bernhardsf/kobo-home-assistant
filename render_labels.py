"""Rasterize only the three labels, line icons and numeric glyphs for the native bar."""
from pathlib import Path
import os,sys
from playwright.sync_api import sync_playwright
from catalog import languages,rows

draw = r"""({text,weight,icon})=>{
    const canvas=document.createElement("canvas");
    canvas.width=280;canvas.height=40;
    const g=canvas.getContext("2d");
    g.fillStyle="#000";
    g.font=weight+" 27px Arial,sans-serif";
    g.textBaseline="alphabetic";
    const x=icon?52:0;
    if(icon){
        g.save();g.translate(1,1);g.scale(1.55,1.55);
        g.lineWidth=1.8;g.lineCap=g.lineJoin="round";
        g.stroke(new Path2D(icon));g.restore();
    }
    g.fillText(text,x,29);
    const w=Math.ceil(g.measureText(text).width+x);
    const data=g.getImageData(0,0,w,40).data;
    return [w,Array.from({length:w*40},(_,i)=>data[i*4+3])];
}"""
labels=[
    ('Floor plan','M3 3h18v18H3zM11 3v6m0 4v8M3 12h5m7 1h5'),
    ('Scenes','M10 4c0 5-3 8-8 9 5 1 8 4 8 9 1-5 4-8 9-9-5-1-8-4-9-9ZM19 2v6m-3-3h6'),
    ('Tesla','M3 17v-6l3-7h12l3 7v6H3zM3 11h18M5 17v3m14-3v3M6 14h2m8 0h2')]
def render(path):
    with sync_playwright() as pw, path.open('w') as out:
        browser=pw.chromium.launch(executable_path=os.getenv('CHROME','/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'))
        page=browser.new_page(offline=True)
        def group(name,items):
            out.write('static const struct glyph '+name+'[]={\n')
            for text,weight,icon in items:
                w,vals=page.evaluate(draw,dict(text=text,weight=weight,icon=icon))
                assert w<249
                packed=bytes(sum(round(v*3/255) << (2*j) for j,v in enumerate(vals[i:i+4])) for i in range(0,len(vals),4))
                out.write('{'+str(w)+',(const unsigned char*)"'+''.join('\\%03o'%b for b in packed)+'"},\n')
            out.write('};\n')
        translations={row[0]:row for row in rows}
        out.write('static const char *const bar_codes[]={' + ','.join('"'+c+'"' for c in languages) + '};\n')
        group('tabs',[(translations[label][i] if label in translations else label,w,icon)
                      for i in range(len(languages)) for w in (400,700) for label,icon in labels])
        group('digits',[(ch,400,'') for ch in '0123456789%'])
        browser.close()
if __name__=='__main__':render(Path(sys.argv[1]))
