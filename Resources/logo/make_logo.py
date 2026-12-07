import math
C="#00FFFF"; C2="#008080"; BG="#000"; S=7  # stroke
H=60  # cap height
def arcpath(cx,cy,r,a0,a1):
    # angles in degrees, 0 = up, clockwise
    def pt(a): return (cx+r*math.sin(math.radians(a)), cy-r*math.cos(math.radians(a)))
    x0,y0=pt(a0); x1,y1=pt(a1); large=1 if (a1-a0)%360>180 else 0
    return f"M{x0:.2f} {y0:.2f} A{r} {r} 0 {large} 1 {x1:.2f} {y1:.2f}"
def letters(x0,y0,gap=26,col=C,sw=S):
    h=H; r=h/2; out=[]; x=x0
    def p(d): out.append(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="{sw}" stroke-linecap="butt" stroke-linejoin="miter"/>')
    # T
    w=44; p(f"M{x} {y0+S/2} H{x+w} M{x+w/2} {y0+S/2} V{y0+h}"); x+=w+gap
    # O (circle)
    p(f"M{x+r} {y0+S/2} A{r-S/2} {r-S/2} 0 1 1 {x+r-0.01} {y0+S/2}"); x+=h+gap
    # R
    w=40; bowl=h*0.52
    p(f"M{x+S/2} {y0+h} V{y0+S/2} H{x+w-bowl/2} A{bowl/2-S/2} {bowl/2-S/2} 0 0 1 {x+w-bowl/2} {y0+bowl-S/2} H{x+S/2} M{x+w*0.55} {y0+bowl-S/2} L{x+w} {y0+h}"); x+=w+gap
    # Q = knob: ring with gap + pointer
    cx=x+r; cy=y0+r; rr=r-S/2
    p(arcpath(cx,cy,rr,160,470))
    ang=math.radians(135)
    p(f"M{cx+(rr*0.45)*math.sin(ang):.2f} {cy-(rr*0.45)*math.cos(ang):.2f} L{cx+(rr+12)*math.sin(ang):.2f} {cy-(rr+12)*math.cos(ang):.2f}")
    x+=h+gap
    # U
    w=44; p(f"M{x+S/2} {y0} V{y0+h-w/2} A{w/2-S/2} {w/2-S/2} 0 0 0 {x+w-S/2} {y0+h-w/2} V{y0}"); x+=w+gap
    # I
    p(f"M{x+S/2} {y0} V{y0+h}"); x+=S+gap
    # S
    w=42; a=h/4
    p(f"M{x+w} {y0+S/2} H{x+a} A{a-S/2} {a-S/2} 0 0 0 {x+a} {y0+h/2} H{x+w-a} A{a-S/2} {a-S/2} 0 0 1 {x+w-a} {y0+h-S/2} H{x}")
    x+=w+gap
    # E
    w=38; p(f"M{x+w} {y0+S/2} H{x+S/2} V{y0+h-S/2} H{x+w} M{x+S/2} {y0+h/2} H{x+w*0.82}"); x+=w
    return "\n".join(out), x
def glow(id_,std=6): return f'<filter id="{id_}" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="{std}" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>'
def knob(cx,cy,R,sw,col=C,ticks=True):
    o=[]
    o.append(f'<path d="{arcpath(cx,cy,R,-135,135)}" fill="none" stroke="{C2}" stroke-width="{sw}" />')
    o.append(f'<path d="{arcpath(cx,cy,R,-135,95)}" fill="none" stroke="{col}" stroke-width="{sw}" />')
    a=math.radians(95)
    o.append(f'<path d="M{cx} {cy} L{cx+(R+sw*1.8)*math.sin(a):.2f} {cy-(R+sw*1.8)*math.cos(a):.2f}" stroke="{col}" stroke-width="{sw}" />')
    o.append(f'<circle cx="{cx}" cy="{cy}" r="{sw*0.9}" fill="{col}"/>')
    if ticks:
        for k in range(11):
            t=math.radians(-135+27*k); r1=R+sw*1.3; r2=R+sw*1.3+sw*0.9
            o.append(f'<line x1="{cx+r1*math.sin(t):.2f}" y1="{cy-r1*math.cos(t):.2f}" x2="{cx+r2*math.sin(t):.2f}" y2="{cy-r2*math.cos(t):.2f}" stroke="{C2}" stroke-width="{sw*0.35}"/>')
    return "\n".join(o)
def rings(cx,cy,R,sw,gap=None):
    gap=gap or sw*1.45; o=[]
    spec=[(-150,170,"#00FFFF",1.0),(-60,220,"#00D8D8",0.9),(30,300,"#00A8A8",0.85),(120,380,"#007878",0.8)]
    for k,(a0,a1,col,op) in enumerate(spec):
        r=R-k*gap
        o.append(f'<path d="{arcpath(cx,cy,r,a0,a1)}" fill="none" stroke="{col}" stroke-opacity="{op}" stroke-width="{sw}" stroke-linecap="round"/>')
        if k==0:
            a=math.radians(a1); o.append(f'<circle cx="{cx+r*math.sin(a):.2f}" cy="{cy-r*math.cos(a):.2f}" r="{sw*0.8}" fill="#E8FFFF"/>')
    o.append(f'<circle cx="{cx}" cy="{cy}" r="{sw*0.7}" fill="#00FFFF"/>')
    return "\n".join(o)
def scan(w,h,step=4,op=0.18): return f'<pattern id="scan" width="{w}" height="{step}" patternUnits="userSpaceOnUse"><rect width="{w}" height="{step/2}" fill="#00FFFF" opacity="{op}"/></pattern>'
# 1) Wordmark (horizontal) on black
wm,wx=letters(0,0)
W=int(wx)+120; Hh=200
svg=f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {Hh}" width="{W*2}" height="{Hh*2}">
<defs>{glow("g",5)}{scan(W,4,0.05)}<linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#002424"/><stop offset="1" stop-color="#000"/></linearGradient></defs>
<rect width="{W}" height="{Hh}" fill="url(#bg)"/><rect width="{W}" height="{Hh}" fill="url(#scan)"/>
<g transform="translate(60,62)" filter="url(#g)">{wm}</g>
<text x="60" y="160" font-family="Inter" font-weight="300" font-size="13" letter-spacing="6.5" fill="{C2}">IMPROVISATIONAL SAMPLE LOOPER</text>
</svg>'''
open('torquise_wordmark.svg','w').write(svg)
# 2) Wordmark transparent, plain (for UI header)
open('torquise_wordmark_plain.svg','w').write(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="-4 -4 {wx+8} {H+8}">{wm}</svg>')
# 3) App icon 1024
I=1024; R=300
icon=f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {I} {I}" width="{I}" height="{I}">
<defs>{glow("g",14)}{scan(I,8,0.06)}
<radialGradient id="ib" cx="0.5" cy="0.38" r="0.75"><stop offset="0" stop-color="#004848"/><stop offset="0.55" stop-color="#001a1a"/><stop offset="1" stop-color="#000"/></radialGradient>
<clipPath id="sq"><rect x="100" y="100" width="824" height="824" rx="185"/></clipPath></defs>
<g clip-path="url(#sq)"><rect width="{I}" height="{I}" fill="url(#ib)"/><rect width="{I}" height="{I}" fill="url(#scan)"/></g>
<rect x="100.5" y="100.5" width="823" height="823" rx="185" fill="none" stroke="#00FFFF" stroke-opacity="0.25" stroke-width="3"/>
<g filter="url(#g)">{rings(512,512,262,36,58)}</g>
</svg>'''
open('torquise_icon.svg','w').write(icon)
# 4) Symbol + wordmark lockup stacked
L=f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} 420" width="{W*2}" height="840">
<defs>{glow("g",5)}{scan(W,4,0.05)}<radialGradient id="bg" cx="0.5" cy="0.35" r="0.8"><stop offset="0" stop-color="#003030"/><stop offset="1" stop-color="#000"/></radialGradient></defs>
<rect width="{W}" height="420" fill="url(#bg)"/><rect width="{W}" height="420" fill="url(#scan)"/>
<g filter="url(#g)">{rings(W/2,140,92,12,20)}</g>
<g transform="translate({(W-wx)/2},262)" filter="url(#g)">{wm}</g>
<text x="{W/2}" y="372" text-anchor="middle" font-family="Inter" font-weight="300" font-size="12" letter-spacing="7" fill="{C2}">IMPROVISATIONAL SAMPLE LOOPER</text>
</svg>'''
open('torquise_lockup.svg','w').write(L)
print(W,wx)
# 5) App icon without filters/patterns (JUCE/juceaide-compatible)
def rings_glow(cx,cy,R,sw,gap):
    base=rings(cx,cy,R,sw,gap)
    halo=base.replace('stroke-width="%s"'%sw,'stroke-width="%s"'%(sw*2.2)).replace('stroke-opacity="','stroke-opacity="0.18" data-o="')
    return '<g opacity="0.55">'+halo.replace('fill="#E8FFFF"','fill="#00FFFF" fill-opacity="0.25"')+'</g>'+base
app=f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
<defs><radialGradient id="ib" cx="512" cy="390" r="770" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#004848"/><stop offset="0.55" stop-color="#001a1a"/><stop offset="1" stop-color="#000000"/></radialGradient></defs>
<rect x="100" y="100" width="824" height="824" rx="185" fill="url(#ib)"/>
<rect x="100.5" y="100.5" width="823" height="823" rx="185" fill="none" stroke="#00FFFF" stroke-opacity="0.25" stroke-width="3"/>
{rings_glow(512,512,262,36,58)}
</svg>'''
open('torquise_icon_app.svg','w').write(app)
