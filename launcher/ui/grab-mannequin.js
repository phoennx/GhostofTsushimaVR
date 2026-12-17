// A small, original 3D fitting mannequin. Coordinates are centimetres relative
// to the visor, in the same right/up/forward frame as the editable spheres.
// Static geometry, no runtime downloads, models or hardware acceleration needed.
(() => {
  'use strict';
  function mannequin() {
    const points = [], faces = [];
    const point = (x,y,z) => points.push([x,y,z])-1;
    const triangle = (a,b,c,cloth) => faces.push([a,b,c,cloth]);
    const quad = (a,b,c,d,cloth) => { triangle(a,b,c,cloth); triangle(c,d,a,cloth); };
    const silk = [119,143,131], shade = [78,105,97], wool = [82,100,94];
    const leather = [59,71,66], ink = [32,44,45], cord = [203,173,118], trim = [168,159,127];
    const stone = [174,181,159], mask = [92,108,97];

    // Loft a sequence of horizontal rings [height, width radius, depth radius,
    // lateral centre, forward centre, material down to the next ring].
    function loft(material, rings, side = 1, folds = 0, n = 20) {
      const sections = rings.map(([y,rx,rz,x=0,z=-4]) =>
        Array.from({length:n},(_,i) => {
          const a = 2*Math.PI*i/n, f = 1-(i%2)*folds;
          return point(x*side + rx*Math.sin(a)*f, y, z + rz*Math.cos(a)*f);
        }));
      sections.forEach((ring,k) => {
        const next = sections[k+1];
        if (next) {
          const dye = rings[k][5] || material;
          ring.forEach((v,i) => quad(v, ring[(i+1)%n], next[(i+1)%n], next[i], dye));
        }
      });
      for (const ring of [sections[0],sections[sections.length-1]]) {
        for (let i=2;i<n;i++) triangle(ring[0],ring[i-1],ring[i],material);
      }
    }
    function braid(material, path) {
      // Each pair of points follows the garment, allowing raised hems and seams.
      let prev;
      for (const [x,y,z,dx,dy] of path) {
        const row = [point(x-dx,y-dy,z),point(x+dx,y+dy,z)];
        if (prev) quad(...prev,row[1],row[0],material);
        prev = row;
      }
    }

    // Blank training mask and headset with a brass rim and cloth strap.
    loft(stone,[[10,3,4,0,-2],[8,6.7,7,0,-2],[4,8.1,9.2,0,-2],[0,8.5,9.7,0,-2],
      [-5,8,9,0,-1.5],[-10,6,7,0,-.8],[-12,3.5,4.7,0,1.2]]);
    loft(mask,[[-3,8.7,9.2,0,-1],[-6,8.3,9.5,0,-1],[-10.5,6.5,7.5,0,-.5],[-12.5,3.2,4.5,0,1.5]]);
    loft(leather,[[2.8,9,10,0,-2],[-1.5,9,10,0,-2]]);
    loft(ink,[[4.5,7.5,3.4,0,6.1,cord],[3.9,9.8,4.5,0,6.1],
      [2.8,10.8,5.1,0,6.1],[-1.8,10.4,5.4,0,5.9],[-3.4,8.1,3,0,6.3]]);
    loft(leather,[[-8,5.8,6],[-18,6,6]]);
    loft(shade,[[-11,7.4,7.4],[-13,8,8],[-15,7.7,8.5],[-20,10,9]]);
    loft(silk,[[-14,7,7],[-17,17,9],[-21,21,10.5],[-30,19.7,12],[-36,18,11.5],
      [-47,15,10],[-51,16,10.5],[-58,15,10.5],[-67,17.5,12]]);

    // Overlapping jacket fronts and collar.
    for (const s of [1,-1]) {
      const d = s === 1 ? 0 : 1;
      braid(leather,[[7*s,-13,1,2*s,1],[8*s,-17,4.8,2*s,.8],[5*s,-23,7.5,2*s,1],
        [0,-31,8.6+d,2*s,1],[-6*s,-40,7,2*s,1],[-10*s,-50,4.8,2*s,1]]);
      braid(trim,[[6*s,-13,1.2,.34*s,.2],[6.4*s,-17,5,.34*s,.2],[3.6*s,-23,7.7,.36*s,.2],
        [-1.5*s,-31,8.8+d,.36*s,.2],[-7.4*s,-40,7.3,.36*s,.2],[-11.4*s,-50,5,.36*s,.2]]);
    }
    braid(trim,[[0,-21,-14.9,0,0],[0,-26,-16,4.4,0],[0,-31,-16.5,0,0]]);
    braid(shade,[[0,-22.5,-15.3,0,0],[0,-26,-16.3,3,0],[0,-29.5,-16.7,0,0]]);
    loft(leather,[[-48,16.4,11.2],[-52,17.2,11.8,0,-4,cord],[-53,17.3,11.9],
      [-56,17.4,12,0,-4,cord],[-57,17.5,12.1],[-60,17.5,12.2]]);
    loft(cord,[[-51,2.2,2,4,7.5],[-54.5,3.6,2.8,4,8],[-58,2,2,4,7.5]],1,0,8);
    loft(shade,[[-59,17.6,12.4],[-66,20,14],[-78,22.5,15,0,-4,trim],[-79,22.6,15.2]],1,.07,32);
    braid(trim,[[4,-57,8.1,1,0],[6,-65,10,1,0],[11,-74,10.1,.85,.6]]);

    for (const s of [-1,1]) {
      // Relaxed A pose, with room between each arm and the belt.
      loft(silk,[[-17,3,4,18],[-20,6.3,8,19.6],[-24,7.5,8.5,21],
        [-32,7.3,7.5,24.5],[-39,8,8,26.7,-4,leather],[-41.5,8,8,27.5]],s);
      loft(wool,[[-38,5.5,6.2,26.8],[-47,5.4,5.4,29.8],[-53,5.5,5.7,32,-2],
        [-65,3.7,4.2,36,-.5],[-70,3.1,3.8,37.5,1]],s);
      loft(leather,[[-49,5.9,6.1,30.7,-3,trim],[-50,6,6.2,31,-2.8],[-56,5.3,5.8,33.2,-1.8],
        [-63,4.7,5,35.5,-.8,trim],[-64,4.7,5.1,35.8,-.5],[-66,4.2,4.6,36.5,0]],s);
      loft(mask,[[-68,3.3,4.2,37,1],[-74,3.2,5,38,1.8],[-79,2.9,4.8,39,2.4],
        [-84,2,3.5,39.2,3],[-85.5,1.3,2,39,3.5]],s);
      loft(mask,[[-71,1.5,2,37.4,5],[-75,2,2.2,36.5,6],[-80,1.2,1.6,35.8,6.4]],s,0,10);
      // Pleated trousers, wrapped shins and split-toe boots.
      loft(wool,[[-67,9,11,9],[-83,10.4,11.8,10.4],[-92,10.2,10.5,11.2],
        [-101,8.9,10.7,12],[-110,7.7,9.4,13,-2.6],[-115,6.5,7,13.7,-2.5]],s,.1);
      loft(leather,[[-111,6.5,7.7,13],[-115,7.2,8.2,13.6,-3,trim],[-116,7.2,8.2,13.7,-3],
        [-124,6.7,7.5,14.1,-4],[-131,6.2,6.8,14.8,-5],[-142,4.7,5.8,15.7,-5,shade],
        [-145,4.4,5.8,15.9,-5],[-151,4.1,5.5,16,-5]],s);
      loft(mask,[[-148,4.6,6,16,-5],[-153,4.8,7,16,-4],[-156,5.3,11.8,17,.7],
        [-158.5,5.4,12.2,17,1,ink],[-161,5.4,12.3,17,1]],s);
    }
    return {points,faces};
  }
  let mesh;
  // A small depth buffer keeps the silhouette, sleeves and lapels correct from
  // every angle, including when the view is exactly side-on. Draw on view
  // changes only. Handles and circles are a separate interactive SVG overlay.
  window.drawGoTVRMannequin = (canvas,project,pixelsPerCm) => {
    mesh ??= mannequin();
    const ratio = Math.max(2,Math.min(devicePixelRatio,3));
    const vertices = mesh.points.map(([x,y,z]) => {
      const p = project(x,y,z);
      return [p.x*ratio,p.y*ratio,p.depth];
    });
    const xs = vertices.map(p=>p[0]), ys = vertices.map(p=>p[1]);
    const left = Math.floor(Math.min(...xs))-2, top = Math.floor(Math.min(...ys))-2;
    const width = Math.ceil(Math.max(...xs))-left+3, height = Math.ceil(Math.max(...ys))-top+3;
    Object.assign(canvas.style,{left:left/ratio+'px',top:top/ratio+'px',width:width/ratio+'px',height:height/ratio+'px'});
    canvas.width = width;
    canvas.height = height;
    const ctx = canvas.getContext('2d');
    const image = ctx.createImageData(width,height), pixels = image.data;
    const depths = new Float32Array(width*height).fill(-Infinity);
    for (const [i,j,k,dye] of mesh.faces) {
      const [x,y,z] = vertices[i], [bx,by,bz] = vertices[j], [cx,cy,cz] = vertices[k];
      const ux=bx-x, uy=by-y, vx=cx-x, vy=cy-y;
      const det = ux*vy-uy*vx;
      if (Math.abs(det)<.01) continue;
      const fromX=Math.floor(Math.min(x,bx,cx)), toX=Math.ceil(Math.max(x,bx,cx));
      const fromY=Math.floor(Math.min(y,by,cy)), toY=Math.ceil(Math.max(y,by,cy));
      // Light the facets in viewport space, from a soft light above the left shoulder.
      const dzx=(vy*(bz-z)-uy*(cz-z))/det, dzy=(ux*(cz-z)-vx*(bz-z))/det;
      const scale = pixelsPerCm*ratio;
      const nx=dzx*scale, ny=dzy*scale, nz=1/Math.hypot(nx,ny,1);
      const light=.59+.58*Math.max(0,(.42*nx+.81*ny+.44)*nz)+.23*(1-nz)**3;
      for (let row=fromY;row<=toY;row++) {
        let index=(row-top)*width+fromX-left;
        for (let col=fromX;col<=toX;col++,index++) {
          const dx=col+.5-x, dy=row+.5-y;
          const a=(vy*dx-vx*dy)/det, b=(ux*dy-uy*dx)/det;
          if (a<0 || b<0 || a+b>1) continue;
          const d=z+dzx*dx+dzy*dy;
          if (d<=depths[index]) continue;
          depths[index]=d;
          const p=index*4;
          pixels[p]=dye[0]*light; pixels[p+1]=dye[1]*light; pixels[p+2]=dye[2]*light; pixels[p+3]=255;
        }
      }
    }
    // One inked outline where a surface ends or crosses a more distant limb.
    for (let i=width;i<depths.length-width;i++) {
      const d=depths[i];
      if (d===-Infinity || d-Math.min(depths[i-1],depths[i+1],depths[i-width],depths[i+width])<4) continue;
      const p=4*i;
      pixels[p]=211; pixels[p+1]=209; pixels[p+2]=180;
    }
    ctx.putImageData(image,0,0);
  };
})();
