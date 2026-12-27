"""Round magnetic case for the Waveshare ESP32-S3-Touch-AMOLED-1.43 (board without metal case).

Run:  /Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P make_case.py
Writes ring.stl and back.stl (print orientation) and the preview pictures.
All sizes in mm. z = 0 is the front of the glass, +z points to the coffee machine.
x is as seen from BEHIND, y is up, USB-C is at the bottom.
"""
import bpy, bmesh, math, os, sys
from mathutils import Matrix, Vector
HERE = os.path.dirname(os.path.abspath(__file__))

# ---- change these if something does not fit ----
MAGNET_D, MAGNET_H = 10.0, 3.0   # round magnets, 4 pieces
MAGNET_GAP = 0.3                 # added to the diameter
MAGNET_SKIN = 0.4                # plastic between magnet and machine
GLASS_GAP = 0.3                  # around the glass, per side
USB_W, USB_T = 13.0, 8.0         # opening for the body of the USB-C plug
WIRE_W = 6.0                     # opening for the 4 thin wires (UART)
# ---- board, from Waveshare's drawing ----
GLASS_R, PCB_BACK, STANDOFF = 23.0, 6.2, 4.0
SCREWS = [(-15.75, 11.6), (15.75, 11.6), (-16.0, -11.5), (16.0, -11.5)]
USB_Z = PCB_BACK + 1.6
UART_ANGLE = -51                 # connector J10
# ---- case ----
R = 27.0                         # outer radius
PLATE_R, SEAT_R = 25.0, 25.2
SEAT_Z = 12.0                    # inner face of the back
BACK_Z = SEAT_Z + 0.1 + MAGNET_H + MAGNET_SKIN
FRONT_Z = -1.4
LIP_Z = -0.15                    # small play so the glass is never squeezed
LIP_R = 22.0
MAGNETS = [(0, 18), (18, 0), (0, -18), (-18, 0)]

bpy.ops.wm.read_factory_settings(use_empty=True)

def link(name, bm):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o)
    return o

def revolve(name, pts, n=256):
    """Closed (r, z) outline turned around z; r = 0 is allowed."""
    bm = bmesh.new(); rings = []
    for r, z in pts:
        if r == 0: rings.append([bm.verts.new((0, 0, z))] * n)
        else: rings.append([bm.verts.new((r*math.cos(2*math.pi*i/n), r*math.sin(2*math.pi*i/n), z)) for i in range(n)])
    for a, b in zip(rings, rings[1:] + rings[:1]):
        for i in range(n):
            j = (i+1) % n; vs = []
            for v in (a[i], a[j], b[j], b[i]):
                if v not in vs: vs.append(v)
            if len(vs) > 2: bm.faces.new(vs)
    return link(name, bm)

def cyl(x, y, z0, z1, r, n=64):
    o = revolve('c', [(0, z0), (r, z0), (r, z1), (0, z1)], n)
    o.data.transform(Matrix.Translation((x, y, 0))); return o

def box(x0, x1, y0, y1, z0, z1, angle=0):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    o = link('b', bm)
    o.data.transform(Matrix.Rotation(math.radians(angle), 4, 'Z') @
        Matrix.Translation(((x0+x1)/2, (y0+y1)/2, (z0+z1)/2)) @ Matrix.Diagonal((x1-x0, y1-y0, z1-z0, 1)))
    return o

def op(a, b, how, keep=False):
    m = a.modifiers.new('m', 'BOOLEAN'); m.operation = how; m.object = b; m.solver = 'MANIFOLD'
    me = bpy.data.meshes.new_from_object(a.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    a.modifiers.clear(); a.data = me
    if not keep: bpy.data.objects.remove(b)
    return a

def copy(o):
    c = o.copy(); c.data = o.data.copy(); bpy.context.collection.objects.link(c); return c

def volume(o):
    bm = bmesh.new(); bm.from_mesh(o.data); v = bm.calc_volume()
    bad = sum(not e.is_manifold for e in bm.edges); bm.free(); return v, bad

usb_z0, usb_z1 = USB_Z - USB_T/2, USB_Z + USB_T/2
wire_z0 = PCB_BACK - 0.7

# ---- ring: front lip, wall, seat for the back ----
ring = revolve('ring', [(GLASS_R, FRONT_Z), (R-1.5, FRONT_Z), (R, FRONT_Z+1.5), (R, BACK_Z-0.6), (R-0.6, BACK_Z),
    (SEAT_R, BACK_Z), (SEAT_R, SEAT_Z), (GLASS_R+GLASS_GAP, SEAT_Z), (GLASS_R+GLASS_GAP, LIP_Z),
    (LIP_R, LIP_Z), (LIP_R, LIP_Z-0.4)])
op(ring, box(-USB_W/2, USB_W/2, -R-2, -20, usb_z0, BACK_Z+1), 'DIFFERENCE')
op(ring, box(20, R+2, -WIRE_W/2, WIRE_W/2, wire_z0, BACK_Z+1, UART_ANGLE), 'DIFFERENCE')

# ---- back: fills the two openings behind the cables, so it can only go in one way ----
back = revolve('back', [(0, SEAT_Z), (PLATE_R, SEAT_Z), (PLATE_R, BACK_Z), (0, BACK_Z)])
tabs = box(-USB_W/2+.2, USB_W/2-.2, -R-2, -20, SEAT_Z, BACK_Z)
op(tabs, box(20, R+2, -WIRE_W/2+.2, WIRE_W/2-.2, SEAT_Z, BACK_Z, UART_ANGLE), 'UNION')
op(tabs, revolve('t', [(0, SEAT_Z-1), (R, SEAT_Z-1), (R, BACK_Z-0.6), (R-0.6, BACK_Z), (0, BACK_Z)]), 'INTERSECT')
op(back, tabs, 'UNION')
for x, y in SCREWS: op(back, cyl(x, y, PCB_BACK+STANDOFF, SEAT_Z+0.5, 2.4), 'UNION')
for x, y in SCREWS:
    op(back, cyl(x, y, 5, 20, 1.4), 'DIFFERENCE')
    op(back, cyl(x, y, BACK_Z-2.2, 20, 2.2), 'DIFFERENCE')
for x, y in MAGNETS: op(back, cyl(x, y, SEAT_Z-1, BACK_Z-MAGNET_SKIN, (MAGNET_D+MAGNET_GAP)/2), 'DIFFERENCE')

# ---- stand-in for the board, only for checking and pictures ----
glass = cyl(0, 0, 0, 0.7, GLASS_R, 256)
lit = cyl(0, 0, -0.02, 0.1, 36.75/2, 256)
frame = cyl(0, 0, 0.7, 4.6, 22.25, 128)
pcb = cyl(0, 0, 4.6, PCB_BACK, 21.4, 128)
stand = [cyl(x, y, PCB_BACK, PCB_BACK+STANDOFF, 2.0) for x, y in SCREWS]
heads = [box(s*15.9-2.1, s*15.9+2.1, -5, 5, PCB_BACK, 11.1) for s in (-1, 1)]
usb = box(-4.5, 4.5, -22.85, -15.5, PCB_BACK, PCB_BACK+3.2)
sock = [box(17.3, 21.9, -3.1, 3.1, PCB_BACK, PCB_BACK+2.9, a) for a in (UART_ANGLE, 180-UART_ANGLE)]
plug = box(-5.75, 5.75, -48, -23.2, USB_Z-3.25, USB_Z+3.25)
wires = [box(21.9, 48, i*1.1-.4, i*1.1+.4, PCB_BACK+1.0, PCB_BACK+1.8, UART_ANGLE) for i in (-1.5, -.5, .5, 1.5)]
mags = [cyl(x, y, BACK_Z-MAGNET_SKIN-MAGNET_H, BACK_Z-MAGNET_SKIN, MAGNET_D/2) for x, y in MAGNETS]
board = [glass, frame, pcb, usb, plug] + stand + heads + sock + wires + mags

ok = True
for o in (ring, back):
    v, bad = volume(o); d = o.dimensions
    print(f'CHECK {o.name}: {v/1000:.1f} cm3, open edges {bad}'); ok &= bad == 0 and v > 0
    for b in board:
        c = op(copy(o), b, 'INTERSECT', keep=True); v = volume(c)[0] if c.data.polygons else 0
        if v > 0.01: print(f'CHECK COLLISION {o.name} / {b.name}: {v:.2f} mm3'); ok = False
        bpy.data.objects.remove(c)
c = op(copy(ring), back, 'INTERSECT', keep=True); v = volume(c)[0] if c.data.polygons else 0
print(f'CHECK ring/back overlap {v:.3f} mm3'); ok &= v < 0.01; bpy.data.objects.remove(c)
print('CHECK size: diameter', 2*R, 'depth', round(BACK_Z-FRONT_Z, 1)); print('CHECK', 'ALL OK' if ok else 'FAILED')

def export(o, m, name):
    c = copy(o); c.data.transform(m)
    zs = [v.co.z for v in c.data.vertices]; c.data.transform(Matrix.Translation((0, 0, -min(zs))))
    bpy.ops.object.select_all(action='DESELECT'); c.select_set(True); bpy.context.view_layer.objects.active = c
    bpy.ops.wm.stl_export(filepath=os.path.join(HERE, name), export_selected_objects=True)
    bpy.context.view_layer.update(); print('CHECK', name, [round(x, 1) for x in c.dimensions]); bpy.data.objects.remove(c)
export(ring, Matrix.Identity(4), 'ring.stl')                    # front face on the bed
export(back, Matrix.Rotation(math.pi, 4, 'X'), 'back.stl')      # machine side on the bed
if not ok: sys.exit(1)

# ---- pictures ----
def mat(name, col, rough=.5, metal=0, emit=0):
    m = bpy.data.materials.new(name); m.use_nodes = True; p = m.node_tree.nodes['Principled BSDF']
    p.inputs['Base Color'].default_value = (*col, 1); p.inputs['Roughness'].default_value = rough; p.inputs['Metallic'].default_value = metal
    if emit: p.inputs['Emission Color'].default_value = (*col, 1); p.inputs['Emission Strength'].default_value = emit
    return m
white, black = mat('w', (.8, .8, .78), .55), mat('k', (.01, .01, .012), .15)
def paint(os_, m):
    for o in os_: o.data.materials.clear(); o.data.materials.append(m)
paint([ring, back], white); paint([glass, plug, *heads, *wires], black); paint([lit], mat('lit', (.02, .05, .09), .1, 0, .6))
paint([frame], mat('f', (.3, .3, .3))); paint([pcb], mat('p', (.01, .06, .2))); paint(stand, mat('g', (.8, .5, .15), .3, 1))
paint([usb, *mags], mat('s', (.7, .7, .72), .25, 1)); paint(sock, mat('j', (.85, .82, .7)))
S = bpy.context.scene; S.render.engine = 'CYCLES'; S.cycles.samples = 64; S.cycles.use_denoising = True
S.view_settings.view_transform = 'AgX'; S.render.resolution_x, S.render.resolution_y = 1200, 1000
S.world = bpy.data.worlds.new('w'); S.world.use_nodes = True
S.world.node_tree.nodes['Background'].inputs[0].default_value = (.55, .6, .68, 1); S.world.node_tree.nodes['Background'].inputs[1].default_value = .45
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); S.collection.objects.link(cam); S.camera = cam; cam.data.lens = 70; cam.data.clip_end = 5000
def look(o, frm, to): 
    # y is up; build the camera axes by hand
    f = (Vector(to)-Vector(frm)).normalized(); r = f.cross(Vector((0, 1, 0))).normalized(); u = r.cross(f)
    o.matrix_world = Matrix.Translation(frm) @ Matrix((r, u, -f)).transposed().to_4x4()
lights = []
for p, e, s in (((-120, 160, -160), 5e5, 90), ((140, 60, -120), 2e5, 120), ((-120, 160, 160), 5e5, 90), ((140, 60, 140), 2e5, 120)):
    l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'AREA')); l.data.energy = e; l.data.size = s
    S.collection.objects.link(l); look(l, p, (0, 0, 5)); lights.append(l)
def shot(name, frm, to=(0, 0, 6)):
    look(cam, frm, to); S.render.filepath = os.path.join(HERE, name); bpy.ops.render.render(write_still=True)
shot('front.png', (75, 25, -170), (0, -6, 6))
shot('back.png', (45, 25, 170), (0, -6, 6))
def lift(objs, dz):
    for o in objs: o.location.z += dz
lift([back], 34); lift(mags, 22); lift([ring], -26)
shot('exploded.png', (190, 80, 150), (0, -5, 6))
