import sys,numpy as np,cv2
f,W,H,out=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),sys.argv[4]; ow,oh=(int(sys.argv[5]),int(sys.argv[6])) if len(sys.argv)>5 else (W,H)
a=np.fromfile(f,np.float32).reshape(H,W,3)
b=np.maximum(a-1.1,0); s=W/1920; B=np.zeros_like(a)
q=cv2.resize(b,(W//4,H//4),interpolation=cv2.INTER_AREA)
for r,w in((3,.10),(10,.07),(34,.05)): B+=cv2.resize(cv2.GaussianBlur(q,(0,0),r*s),(W,H))*w
a=(a+B)*.78
a=np.clip((a*(2.51*a+.03))/(a*(2.43*a+.59)+.14),0,1)**(1/2.2)
g=a.mean(2,keepdims=True); a=np.clip(g+(a-g)*1.14,0,1)
i=(a*255+.5).astype(np.uint8)[:,:,::-1]
if (ow,oh)!=(W,H): i=cv2.resize(i,(ow,oh),interpolation=cv2.INTER_AREA)
cv2.imwrite(out,i,[cv2.IMWRITE_JPEG_QUALITY,93])
