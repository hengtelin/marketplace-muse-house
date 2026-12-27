#!/usr/bin/env python3
"""Code similarity: silhouette IoU + palette + aspect. Usage: score.py ref candidate [feature_json]"""
import sys, json
from PIL import Image
import numpy as np
def load(p):
    im=Image.open(p); im.seek(0); return im.convert('RGB')
def mask(im):
    a=np.asarray(im).astype(int)
    bg=np.median(np.concatenate([a[:5,:5].reshape(-1,3),a[:5,-5:].reshape(-1,3),a[-5:,:5].reshape(-1,3),a[-5:,-5:].reshape(-1,3)]),axis=0)
    d=np.abs(a-bg).sum(axis=2)
    m=d>60
    # drop floor/stage lines only at edges (centre columns of a tight crop
    # are >90% fg for tall characters -- dropping them split Bangboo ref)
    h,w=m.shape
    rows=np.where(m.mean(axis=1)>0.9)[0]; m[rows[rows>h*0.85],:]=False
    cols=np.where(m.mean(axis=0)>0.9)[0]; m[:,cols[(cols<w*0.05)|(cols>w*0.95)]]=False
    from scipy import ndimage
    lab,n=ndimage.label(m)
    if n>1:
        sizes=ndimage.sum(m,lab,range(1,n+1)); order=np.argsort(sizes)[::-1]
        main=1+int(order[0])
        # multi-panel contact sheet: second panel ~same size -> largest only
        panel=sizes[order[1]]>0.5*sizes[order[0]]
        ys,xs=np.where(lab==main); my0,my1,mx0,mx1=ys.min(),ys.max(),xs.min(),xs.max()
        gap=0.10*(my1-my0); keep=[main]
        if not panel:
            # keep nearby appendages disconnected by light-on-light gaps
            # (Bangboo white ear on white bg); far components are props/bg
            for i,sz in enumerate(sizes,1):
                if i==main or sz<30: continue
                yy,xx=np.where(lab==i)
                dx=max(mx0-xx.max(),xx.min()-mx1,0); dy=max(my0-yy.max(),yy.min()-my1,0)
                if dx<=gap and dy<=gap: keep.append(i)
        m=np.isin(lab,keep)
    m=ndimage.binary_fill_holes(m)
    # remove floor line rows: rows >95% fg in bottom
    return m,a
def norm(m,size=128):
    ys,xs=np.where(m)
    if len(ys)==0: return np.zeros((size,size),bool),(0,0)
    y0,y1,x0,x1=ys.min(),ys.max()+1,xs.min(),xs.max()+1
    crop=m[y0:y1,x0:x1]
    im=Image.fromarray((crop*255).astype('uint8')).resize((size,size),Image.NEAREST)
    return np.asarray(im)>0,((x1-x0)/(y1-y0),(y1-y0))
def palette(a,m):
    px=a[m]; q=(px//32).astype(int); idx=q[:,0]*64+q[:,1]*8+q[:,2]
    h=np.bincount(idx,minlength=512).astype(float); return h/max(h.sum(),1)
def score(ref,cand,features=None):
    rm,ra=mask(load(ref)); cm,ca=mask(load(cand))
    rn,(raspect,_)=norm(rm); cn,(caspect,_)=norm(cm)
    iou=(rn&cn).sum()/max((rn|cn).sum(),1)
    rp,cp=palette(ra,rm),palette(ca,cm)
    pal=1-0.5*np.abs(rp-cp).sum()
    asp=max(0,1-abs(np.log(caspect/raspect)))
    code=10*(0.5*iou+0.3*pal+0.2*asp)
    fg_frac=float(rm.mean()); out=dict(ref_fg_frac=round(fg_frac,3),code_valid=bool(fg_frac<0.85),iou=round(float(iou),3),palette=round(float(pal),3),aspect=round(float(asp),3),code_score=round(float(code),2))
    if features:
        f=json.load(open(features)); vals=list(f.values()); out['feature_checklist']=f
        out['feature_score']=round(10*sum(vals)/len(vals),2)
        out['combined_code_feature']=round(0.5*code+0.5*out['feature_score'],2)
        out['similarity_code_feature']=out['combined_code_feature']  # eval v2 name; final similarity blends blind judge 50/50
    return out
if __name__=='__main__':
    print(json.dumps(score(sys.argv[1],sys.argv[2],sys.argv[3] if len(sys.argv)>3 else None),indent=1))
