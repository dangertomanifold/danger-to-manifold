# Studio pictures of tuning parts, rendered with Blender: python parts.py <out folder> <name>...
import bpy, sys, math
from mathutils import Vector, Matrix
from math import pi, sin, cos, radians as rad
import os; SAMPLES = int(os.environ.get('SAMPLES', 48))
OUT, NAMES = sys.argv[1], sys.argv[2:]
MAT = {}; BENCH = [] # not empty: the picture stands on the steel bench
def mat(name, col, metal, rough, bump=0, scale=60, aniso=0, emit=0):
    if name in MAT: return MAT[name]
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = n.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*col, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
    if aniso: b.inputs['Anisotropic'].default_value = aniso
    if emit: b.inputs['Emission Color'].default_value = (*col, 1); b.inputs['Emission Strength'].default_value = emit
    if bump:
        t = n.nodes.new('ShaderNodeTexNoise'); t.inputs['Scale'].default_value = scale; t.inputs['Detail'].default_value = 6
        u = n.nodes.new('ShaderNodeBump'); u.inputs['Strength'].default_value = bump; u.inputs['Distance'].default_value = .01
        n.links.new(t.outputs['Fac'], u.inputs['Height']); n.links.new(u.outputs['Normal'], b.inputs['Normal'])
        r = n.nodes.new('ShaderNodeMapRange'); r.inputs['To Min'].default_value = max(.05, rough - .1); r.inputs['To Max'].default_value = rough + .12
        n.links.new(t.outputs['Fac'], r.inputs['Value']); n.links.new(r.outputs['Result'], b.inputs['Roughness'])
    MAT[name] = m; return m
def mats():
    MAT.clear()
    g = globals()
    g['STEEL'] = mat('steel', (.62, .63, .65), 1, .22, .08, 90); g['CAST'] = mat('cast', (.55, .56, .58), 1, .48, .55, 220)
    g['ALU'] = mat('alu', (.78, .79, .81), 1, .28, .05, 120); g['BLACK'] = mat('black', (.012, .012, .014), .1, .42, .25, 260)
    g['DARK'] = mat('dark', (.09, .09, .1), 1, .38, .2, 160); g['BLUE'] = mat('blue', (.02, .07, .35), .6, .28)
    g['RED'] = mat('red', (.5, .015, .01), .2, .3); g['ORANGE'] = mat('orange', (.9, .25, .01), .2, .32); g['GOLD'] = mat('gold', (.95, .6, .2), 1, .25)
    g['RUBBER'] = mat('rubber', (.015, .015, .015), 0, .75, .2, 200); g['WHITE'] = mat('white', (.6, .6, .62), 0, .4)
    g['TI'] = mat('ti', (.5, .42, .36), 1, .25, .05, 80); g['GREY'] = mat('grey', (.12, .125, .13), 0, .5, .2, 120); g['GLASS'] = glass(); g['CARBON'] = carbon()
def glass():
    m = mat('glass', (.75, .85, .9), 0, .03); b = m.node_tree.nodes['Principled BSDF']; b.inputs['Transmission Weight'].default_value = .92; return m
def carbon():
    m = mat('carbon', (.02, .02, .022), .3, .3); n = m.node_tree; b = n.nodes['Principled BSDF']; b.inputs['Coat Weight'].default_value = 1; b.inputs['Coat Roughness'].default_value = .04
    c = n.nodes.new('ShaderNodeTexCoord'); k = n.nodes.new('ShaderNodeTexChecker'); k.inputs['Scale'].default_value = 34
    mp = n.nodes.new('ShaderNodeMapping'); mp.inputs['Rotation'].default_value = (0, 0, pi / 4)
    k.inputs['Color1'].default_value = (.006, .006, .007, 1); k.inputs['Color2'].default_value = (.075, .078, .085, 1)
    n.links.new(c.outputs['Object'], mp.inputs[0]); n.links.new(mp.outputs[0], k.inputs[0]); n.links.new(k.outputs[0], b.inputs['Base Color']); return m
def done(o, m, bev=0, seg=3, smooth=True):
    o.data.materials.clear(); o.data.materials.append(m)
    if bev: x = o.modifiers.new('b', 'BEVEL'); x.width = bev; x.segments = seg; x.limit_method = 'ANGLE'; x.angle_limit = rad(35)
    if smooth:
        for p in o.data.polygons: p.use_smooth = True
        o.data.set_sharp_from_angle(angle=rad(38))
        if bev: w = o.modifiers.new('w', 'WEIGHTED_NORMAL'); w.keep_sharp = True
    return o
def box(p, s, m, r=(0, 0, 0), bev=.02): bpy.ops.mesh.primitive_cube_add(size=1, location=p, rotation=r); o = bpy.context.object; o.scale = s; bpy.ops.object.transform_apply(location=False, rotation=False); return done(o, m, bev)
def aim(o, a, b): o.rotation_euler = (Vector(b) - Vector(a)).to_track_quat('Z', 'Y').to_euler()
def cyl(a, b, r, m, r2=None, bev=.01, n=64):
    a, b = Vector(a), Vector(b)
    bpy.ops.mesh.primitive_cone_add(vertices=n, radius1=r, radius2=r if r2 is None else r2, depth=(b - a).length, location=(a + b) / 2); o = bpy.context.object; aim(o, a, b); return done(o, m, bev)
def ring(a, b, ro, ri, m, bev=.008, n=96): # a tube with walls
    a, b = Vector(a), Vector(b); L = (b - a).length; return lathe([(ri, 0), (ro, 0), (ro, L), (ri, L), (ri, 0)], m, a, b - a, bev, n)
def lathe(pts, m, at=(0, 0, 0), axis=(0, 0, 1), bev=0, n=96):
    v, f = [], []; k = len(pts)
    for i in range(n):
        t = 2 * pi * i / n
        v += [(r * cos(t), r * sin(t), z) for r, z in pts]
    for i in range(n):
        for j in range(k - 1): a, b = i * k + j, (i + 1) % n * k + j; f.append((a, b, b + 1, a + 1))
    return mesh(v, f, m, at, axis, bev)
def mesh(v, f, m, at=(0, 0, 0), axis=(0, 0, 1), bev=0):
    d = bpy.data.meshes.new('m'); d.from_pydata(v, [], f); d.update(); o = bpy.data.objects.new('m', d); bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o; bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.remove_doubles(threshold=1e-5); bpy.ops.mesh.normals_make_consistent(inside=False); bpy.ops.object.mode_set(mode='OBJECT')
    o.location = at; o.rotation_euler = Vector(axis).to_track_quat('Z', 'Y').to_euler(); return done(o, m, bev)
def pipe(pts, r, m, closed=False, res=16, radii=None, fill=True):
    c = bpy.data.curves.new('p', 'CURVE'); c.dimensions = '3D'; c.bevel_depth = r; c.bevel_resolution = 10; c.resolution_u = res; c.use_fill_caps = fill
    s = c.splines.new('NURBS'); s.points.add(len(pts) - 1)
    for i, (q, p) in enumerate(zip(s.points, pts)): q.co = (*p, 1); q.radius = radii[i] if radii else 1
    s.use_endpoint_u = not closed; s.use_cyclic_u = closed; s.order_u = 4 if len(pts) > 3 else len(pts)
    o = bpy.data.objects.new('p', c); bpy.context.collection.objects.link(o); c.materials.append(m); return o
def helix(r, h, turns, wire, m, at=(0, 0, 0), r2=None, flat=True, pitch=None):
    n = int(turns * 24); pts = []
    for i in range(n + 1):
        t = i / n; a = t * turns * 2 * pi; z = t if pitch is None else pitch(t); R = r if r2 is None else r + (r2 - r) * t
        pts.append((at[0] + R * cos(a), at[1] + R * sin(a), at[2] + z * h))
    return pipe(pts, wire, m, res=4)
def bolt(p, axis, r=.035, m=None):
    a = Vector(axis).normalized(); p = Vector(p); return cyl(p, p + a * r * .9, r, m or DARK, bev=.005, n=6)
def gear(at, axis, r, w, teeth, m, depth=.09, helic=.0, bore=.3, dog=0):
    v, f = [], []; prof = []
    for i in range(teeth):
        for q, d in ((-.30, 0), (-.16, 1), (.16, 1), (.30, 0)): prof.append(((i + q) * 2 * pi / teeth, r + d * depth))
    k = len(prof); S = 5
    for s in range(S):
        for t, R in prof: v.append((R * cos(t + helic * s / (S - 1)), R * sin(t + helic * s / (S - 1)), w * s / (S - 1)))
    for s in range(S - 1):
        for i in range(k): j = (i + 1) % k; f.append((s * k + i, s * k + j, (s + 1) * k + j, (s + 1) * k + i))
    b0 = len(v)
    for s in (0, w):
        for t, R in prof: v.append((bore * r * cos(t), bore * r * sin(t), s))
    for i in range(k):
        j = (i + 1) % k; f += [(i, j, b0 + j, b0 + i), ((S - 1) * k + i, (S - 1) * k + j, b0 + k + j, b0 + k + i), (b0 + i, b0 + j, b0 + k + j, b0 + k + i)]
    o = mesh(v, f, m, at, axis, .004); a = Vector(axis).normalized(); at = Vector(at)
    ring(at - a * .012, at + a * (w + .012), r * .62, bore * r * .98, m, .01)
    if dog:
        M = a.to_track_quat('Z', 'Y').to_matrix()
        for i in range(dog):
            t = 2 * pi * i / dog; q = at + a * (w + .05) + M @ Vector((r * .5 * cos(t), r * .5 * sin(t), 0)); d = box(q, (.12, .09, .1), m, bev=.012); d.rotation_euler = (M @ Matrix.Rotation(t, 3, 'Z')).to_euler()
    return o
def group(before, loc=(0, 0, 0), rot=(0, 0, 0), scale=1):
    e = bpy.data.objects.new('e', None); bpy.context.collection.objects.link(e)
    for o in set(bpy.context.scene.objects) - before - {e}:
        if o.parent is None: o.parent = e
    e.location, e.rotation_euler, e.scale = loc, rot, (scale,) * 3; return e
now = lambda: set(bpy.context.scene.objects)
def studio(target, dist, az, el, lens=70):
    s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.samples = SAMPLES; s.cycles.use_denoising = True; s.cycles.max_bounces = 6; s.cycles.device = 'CPU'; s.render.threads_mode = 'FIXED'; s.render.threads = 4
    s.render.resolution_x, s.render.resolution_y = 600, 450; s.view_settings.view_transform = 'AgX'; s.view_settings.look = 'AgX - Medium High Contrast'; s.view_settings.exposure = .55
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.02, .028, .045, 1)
    T = Vector(target); a, e = rad(az), rad(el); C = T + dist * Vector((cos(e) * sin(a), -cos(e) * cos(a), sin(e)))
    c = bpy.data.cameras.new('c'); c.lens = lens; o = bpy.data.objects.new('c', c); s.collection.objects.link(o); o.location = C; o.rotation_euler = (T - C).to_track_quat('-Z', 'Y').to_euler(); s.camera = o
    c.dof.use_dof = True; c.dof.focus_distance = dist * .97; c.dof.aperture_fstop = 16 if BENCH else 5.6
    R = Matrix.Rotation(a, 3, 'Z')
    def area(p, size, power, col, sy=None):
        l = bpy.data.lights.new('l', 'AREA'); l.energy = power; l.color = col; l.size = size; l.shape = 'RECTANGLE'; l.size_y = sy or size
        q = bpy.data.objects.new('l', l); s.collection.objects.link(q); q.location = T + R @ Vector(p); q.rotation_euler = (T - q.location).to_track_quat('-Z', 'Y').to_euler()
    area((-1.5, -2.5, 4.5), 3, 260, (.85, .93, 1), 1.2); area((3.5, -2.5, 2), .8, 130, (.8, .9, 1), 3); area((-4, .8, .9), .9, 330, (1, .42, .1), 2.4); area((2.5, 3.5, 2.5), 2, 180, (.4, .62, 1), 1); area((0, -5, .6), 4, 40, (1, 1, 1), .8)
    # a floor that runs into the wall, with a soft light on it behind the part
    v = []; P = 24
    prof = [(-9, 0), (3.0, 0)] + [(3.0 + 2.5 * sin(t * pi / 2 / P), 2.5 - 2.5 * cos(t * pi / 2 / P)) for t in range(1, P + 1)] + [(5.5, 12)]
    for y, z in prof: v += [tuple(R @ Vector((x, y, z))) for x in (-16, 16)]
    f = [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(len(prof) - 1)]
    d = bpy.data.meshes.new('f'); d.from_pydata(v, [], f); fl = bpy.data.objects.new('floor', d); s.collection.objects.link(fl); d.materials.append(bench() if BENCH else mat('floor', (.035, .045, .065), .0, .33)); [setattr(p, 'use_smooth', True) for p in d.polygons]
    l = bpy.data.lights.new('sp', 'SPOT'); l.energy = 900; l.spot_size = rad(75); l.spot_blend = 1; l.color = (.4, .55, .85); q = bpy.data.objects.new('sp', l); s.collection.objects.link(q); q.location = R @ Vector((0, 1.5, 6)); q.rotation_euler = (R @ Vector((0, 5.4, 1.4)) - q.location).to_track_quat('-Z', 'Y').to_euler()

def turned(r, b, h=0): return (r * cos(b), r * sin(b), h)
def ecu():
    box((0, 0, .27), (2.1, 1.5, .34), ALU, bev=.06)
    for i in range(11): box((-.62 + i * .124, .12, .47), (.05, 1.0, .1), ALU, bev=.015)
    box((0, 0, .08), (2.3, 1.62, .06), DARK, bev=.02)
    for x in (-1.08, 1.08):
        for y in (-.7, .7): bolt((x, y, .11), (0, 0, 1), .05, STEEL)
    for x, w in ((-.55, .8), (.42, .9)):
        box((x, -.82, .27), (w, .26, .26), BLACK, bev=.03); box((x, -.955, .27), (w - .08, .02, .18), GREY, bev=.005)
        for i in range(int(w / .07) - 1):
            for z in (.22, .27, .32): cyl((x - w / 2 + .09 + i * .07, -.95, z), (x - w / 2 + .09 + i * .07, -.985, z), .012, GOLD, n=10, bev=0)
    box((.78, .15, .455), (.36, .9, .03), ORANGE, bev=.01)
    for i in range(3): box((.70 + i * .08, .15, .475), (.035, .5 - i * .1, .012), WHITE, bev=0)
    for i, m in enumerate((RED, BLUE, ORANGE, WHITE, BLACK, GREY, BLACK)):
        t = i * .1; pipe([(-.85 + t, -.97, .29), (-.85 + t, -1.25, .3), (-1.05 + t * .9, -1.45, .1 + .015 * i), (-1.7 + t * .4, -1.35 - t * .3, .05), (-2.6, -1.0 - t * .5, .05)], .026, m)
    return (-.05, -.15, .2), 5.6, 28, 32
def piston(at=(0, 0, 0), rot=(0, 0, 0), rod=True):
    b = now(); r = .5
    lathe([(0, .86), (.36, .86), (.40, .90), (.485, .90), (r, .885), (r, .82), (.462, .82), (.462, .785), (r, .785), (r, .72), (.462, .72), (.462, .685), (r, .685), (r, .62), (.468, .62), (.468, .57), (r, .57), (r, .5), (.43, .5), (.43, .62), (0, .66)], ALU)
    for s in (0, pi): # skirts
        v, f = [], []; K = 24
        for i in range(K + 1):
            t = s - pi / 2 + (i / K - .5) * 1.5; h = .02 + .10 * abs(i / K - .5) * 2
            v += [(r * .996 * cos(t), r * .996 * sin(t), h), (r * .996 * cos(t), r * .996 * sin(t), .52), (.45 * cos(t), .45 * sin(t), .52), (.45 * cos(t), .45 * sin(t), h)]
        for i in range(K):
            for j in range(4): f.append((4 * i + j, 4 * i + (j + 1) % 4, 4 * i + 4 + (j + 1) % 4, 4 * i + 4 + j))
        f += [(0, 1, 2, 3), (4 * K, 4 * K + 1, 4 * K + 2, 4 * K + 3)]; mesh(v, f, DARK, bev=.006)
    for x in (-1, 1): ring((x * .24, 0, .3), (x * .40, 0, .3), .2, .115, ALU); box((x * .32, 0, .47), (.14, .34, .2), ALU, bev=.03)
    cyl((-.42, 0, .3), (.42, 0, .3), .112, STEEL); 
    if rod:
        ring((-.12, 0, .3), (.12, 0, .3), .19, .115, STEEL, .015); L = -1.45
        ring((-.13, 0, L), (.13, 0, L), .37, .275, STEEL, .02); ring((-.12, 0, L), (.12, 0, L), .278, .262, GOLD, .003)
        v = [(x, y, z) for z, w in ((.14, .13), (L + .3, .22)) for x, y in ((-.04, -w), (.04, -w), (.04, w), (-.04, w))]; mesh(v, [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], STEEL, bev=.01)
        for y in (-1, 1):
            v = [(x, y * q, z) for z, w0, w1 in ((.14, .09, .15), (L + .28, .17, .27)) for x, q in ((-.12, w0), (.12, w0), (.12, w1), (-.12, w1))]; mesh(v, [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], STEEL, bev=.015)
            box((0, y * .37, L), (.22, .17, .5), STEEL, bev=.03); cyl((0, y * .38, L - .33), (0, y * .38, L - .24), .062, DARK, n=12); box((0, y * .37, L), (.235, .19, .008), DARK, bev=0)
    return group(b, at, rot)
def pistons():
    piston((-.62, .15, 1.86), (0, 0, rad(62))); piston((.5, .3, 1.86), (0, 0, rad(38)))
    e = piston((1.25, -.85, .52), (rad(90), 0, rad(-35)), False); 
    for i in range(2): ring((-.75 + i * .35, -1.05 - .12 * i, .012 + .03 * i), (-.75 + i * .35, -1.05 - .12 * i, .05 + .03 * i), .5, .455, STEEL, .004)
    return (.15, 0, 1.28), 8.6, 12, 9
def gears():
    ax = Vector((1, 0, 0)); y0, z0, z1 = 0, .72, .72
    def shaft(y, z, sizes, x0, mm):
        cyl((x0 - .5, y, z), (x0 + 3.5, y, z), .17, STEEL); cyl((x0 + 3.5, y, z), (x0 + 3.95, y, z), .12, STEEL)
        for i in range(16): t = i * pi / 8; box((x0 + 3.72, y + .12 * cos(t), z + .12 * sin(t)), (.4, .03, .03), STEEL, r=(t, 0, 0), bev=.004)
        x = x0
        for r, n in sizes: gear((x, y, z), ax, r, .3, n, mm, .075, .22 if y > 0 else -.22, .3, 6); x += .56
        for q in (x0 - .42, x0 + 3.22): ring((q, y, z), (q + .16, y, z), .36, .27, STEEL, .012); ring((q + .03, y, z), (q + .13, y, z), .27, .17, DARK, .01)
    shaft(-.05, .78, ((.66, 34), (.60, 31), (.53, 27), (.47, 24), (.42, 21)), -1.75, STEEL)
    shaft(1.05, .62, ((.36, 18), (.42, 21), (.49, 25), (.55, 28), (.60, 31)), -1.75, STEEL)
    gear((1.25, -1.35, .02), (0, 0, 1), .5, .28, 26, STEEL, .07, .2, .42, 6); gear((.0, -1.5, .02), (0, 0, 1), .4, .28, 21, STEEL, .07, .2, .42, 6)
    return (.0, -.1, .55), 8.3, 24, 24
def sequential():
    b = now()
    lathe([(0, 0), (.98, 0), (1.0, .05), (1.0, .14), (.9, .18), (.62, .85), (.60, .9)], CAST, (-2.0, 0, 1.0), (1, 0, 0)); 
    box((-.35, 0, 1.0), (1.7, 1.12, 1.15), CAST, bev=.12); 
    for x in (-1.12, -.62, -.12, .38): 
        box((x, 0, 1.0), (.07, 1.24, 1.27), CAST, bev=.03)
    lathe([(0, 0), (.66, 0), (.66, .08), (.55, .12), (.36, 1.0), (.36, 1.2), (.27, 1.22), (.27, 1.5), (.2, 1.5), (0, 1.5)], CAST, (.5, 0, 1.0), (1, 0, 0))
    for i in range(10): t = i * pi / 5; bolt((.58, .6 * cos(t), 1 + .6 * sin(t)), (1, 0, 0), .04, STEEL)
    for i in range(12): t = i * pi / 6 + .2; bolt((-1.86, .94 * cos(t), 1 + .94 * sin(t)), (1, 0, 0), .045, STEEL)
    cyl((2.0, 0, 1), (2.22, 0, 1), .30, STEEL); [bolt((2.22, .2 * cos(i * pi / 3), 1 + .2 * sin(i * pi / 3)), (1, 0, 0), .035, DARK) for i in range(6)]
    cyl((-.1, -.2, 1.55), (-.1, -.2, 1.75), .27, DARK); cyl((-.1, -.2, 1.75), (-.1, -.2, 1.8), .2, ORANGE)
    box((.45, 0, 1.68), (.5, .4, .22), BLACK, bev=.04); pipe([(.7, 0, 1.68), (1.1, 0, 1.75), (1.4, -.3, 1.6), (1.5, -.8, 1.0)], .03, BLACK)
    cyl((.55, -.05, 1.75), (.40, -.05, 2.75), .04, STEEL); bpy.ops.mesh.primitive_uv_sphere_add(radius=.14, location=(.39, -.05, 2.82)); done(bpy.context.object, BLACK)
    box((-.35, -.6, .95), (.9, .05, .5), DARK, bev=.03)
    for x in (-.72, .02): 
        for z in (.77, 1.13): bolt((x, -.62, z), (0, -1, 0), .035, STEEL)
    group(b, (0, 0, 0)); return (.05, 0, 1.2), 9.2, 32, 16
def shell(cage):
    b = now(); G = mat('body', (.16, .17, .185), .3, .42) if not cage else mat('body2', (.42, .44, .47), .3, .38)
    box((0, 0, .06), (3.9, 2.0, .1), G, bev=.03); box((0, 0, .17), (3.8, .34, .24), G, bev=.09)
    for y in (-.98, .98): box((0, y, .22), (3.9, .14, .36), G, bev=.05)
    for x in (-1.1, -.6, .5, 1.05):
        for y in (-.55, .55): box((x, y, .125), (.06, .62, .04), G, bev=.02)
    box((1.72, 0, .42), (.5, 1.85, .55), G, r=(0, rad(-12), 0), bev=.1); box((-1.95, 0, .62), (.07, 2.0, 1.15), G, bev=.03)
    for y in (-.6, .6): ring((-1.9, y, .75), (-1.82, y, .75), .2, .15, DARK)
    y = .95 # the far side and the roof rails only, so that the cabin can be seen
    pipe([(-1.95, y, 1.1), (-1.3, y, 1.75), (-.9, y * .94, 1.95), (.6, y * .94, 1.98), (1.2, y * .95, 1.8), (1.95, y, 1.0)], .06, G); cyl((.2, y, .35), (.1, y * .94, 1.95), .06, G)
    pipe([(-.9, -y * .94, 1.95), (-1.0, 0, 2.0), (-.9, y * .94, 1.95)], .05, G)
    def seat(x, yy, M):
        q = now(); box((0, 0, .2), (.62, .6, .16), M, bev=.07)
        for s in (-1, 1): box((.0, s * .29, .3), (.55, .1, .26), M, bev=.05); box((.40, s * .27, .75), (.16, .13, .62), M, r=(0, rad(14), 0), bev=.055); box((.50, s * .22, 1.16), (.16, .1, .26), M, r=(0, rad(14), 0), bev=.045)
        box((.42, 0, .72), (.12, .5, .95), M, r=(0, rad(14), 0), bev=.05); box((.53, 0, 1.22), (.12, .4, .3), M, r=(0, rad(14), 0), bev=.055)
        for s in (-.1, .1): pipe([(.44, s, 1.12), (.33, s, 1.0), (.27, s, .6), (.1, s * .6, .31)], .032, RED)
        box((0, 0, .05), (.6, .5, .05), DARK); return group(q, (x, yy, .16))
    if cage:
        R = mat('cage', (.75, .16, .01), .2, .3); T = .05; P = [(.75, 1.88), (-1.1, 1.82)]
        for s in (-.86, .86): pipe([(.75, s, .12), (.75, s, 1.2), (.75, s * .93, 1.75), (.75, s * .75, 1.88)], T, R); pipe([(-1.35, s, .3), (-1.25, s, 1.0), (-.65, s * .94, 1.75), (-.4, s * .9, 1.86), (.75, s * .86, 1.86)], T, R); cyl((.75, s * .9, 1.75), (1.75, s * .75, .72), T, R); cyl((-1.32, s, .38), (.75, s, .95), T * .9, R); cyl((-1.28, s, .85), (.75, s, .38), T * .9, R)
        cyl((.75, -.65, 1.88), (.75, .65, 1.88), T, R); cyl((-.45, -.77, 1.86), (-.45, .77, 1.86), T, R); cyl((.75, -.86, .2), (.75, .72, 1.82), T, R); cyl((.75, -.86, 1.0), (.75, .86, 1.0), T, R); cyl((-1.27, -.86, .95), (-1.27, .86, .95), T, R)
        cyl((-.45, -.7, 1.86), (.75, .7, 1.88), T * .9, R); seat(-.25, -.45, BLACK); at = (0, 0, .95)
    else:
        seat(-.35, -.45, BLACK); at = (0, 0, .9)
        box((-1.55, 0, .95), (.5, 1.8, .4), BLACK, bev=.12); box((-1.35, -.45, 1.13), (.1, .5, .16), GREY, bev=.05)
        bpy.ops.mesh.primitive_torus_add(location=(-1.02, -.45, .98), rotation=(0, rad(-68), 0), major_radius=.24, minor_radius=.028); done(bpy.context.object, BLACK); cyl((-1.02, -.45, .98), (-1.25, -.45, .89), .05, BLACK)
        for i in range(3): t = i * 2 * pi / 3; box((-1.025 + .0, -.45 + .12 * sin(t), .98 + .12 * cos(t)), (.02, .05, .22), ALU, r=(-t, 0, 0), bev=.005)
        cyl((-.75, 0, .3), (-.82, 0, .72), .022, STEEL); bpy.ops.mesh.primitive_uv_sphere_add(radius=.065, location=(-.82, 0, .75)); done(bpy.context.object, BLACK)
        b2 = now(); box((0, 0, .3), (.55, 1.55, .3), GREY, bev=.12); box((.32, 0, .7), (.26, 1.55, .85), GREY, r=(0, rad(12), 0), bev=.1) # the rear bench, taken out
        for s in (-.4, .4): box((-.06, s, .43), (.44, .6, .1), DARK, bev=.05)
        group(b2, (1.1, -2.05, .0), (0, 0, rad(-70)))
    group(b, (0, 0, 0)); return at, 10.5 if cage else 11.3, -32 if cage else -26, 22 if cage else 27
def stripped(): return shell(False)
def cage(): return shell(True)
def carbonkit():
    def sheet(w, d, h, bulge, at, rot, m, th=.03, ribs=False):
        N = 40; v = []; f = []
        for i in range(N + 1):
            for j in range(N + 1):
                x, y = i / N * 2 - 1, j / N * 2 - 1; W = w * (1 - .10 * (y + 1) / 2)
                z = bulge * (1 - x * x) + bulge * .6 * (1 - y * y) + (ribs * .045 * (1 / (1 + math.exp(-60 * (abs(x) - .36 - .1 * y))) - 0) if ribs else 0)
                v.append((x * W, y * d - .10 * (x * x) * (y < 0) * -y * 2 * 0, z))
        for i in range(N):
            for j in range(N): a = i * (N + 1) + j; f.append((a, a + N + 1, a + N + 2, a + 1))
        o = mesh(v, f, m); s = o.modifiers.new('s', 'SOLIDIFY'); s.thickness = th; o.location = at; o.rotation_euler = rot; return o
    sheet(1.25, .95, 0, .10, (-.75, .75, 1.02), (rad(72), 0, rad(14)), CARBON, ribs=True)
    sheet(1.0, .42, 0, .07, (1.35, .55, .45), (rad(68), 0, rad(-16)), CARBON)
    sheet(.62, .42, 0, .03, (1.5, -.35, .42), (rad(66), 0, rad(-26)), GLASS, .02)
    q = now(); M = CARBON
    box((0, 0, .2), (.62, .62, .1), M, bev=.045); box((.42, 0, .75), (.08, .6, 1.05), M, r=(0, rad(14), 0), bev=.035); box((.54, 0, 1.25), (.09, .44, .28), M, r=(0, rad(14), 0), bev=.04)
    for s in (-1, 1): box((0, s * .31, .32), (.6, .06, .28), M, bev=.028); box((.34, s * .30, .75), (.24, .06, .7), M, r=(0, rad(14), 0), bev=.028); box((.44, s * .24, 1.22), (.22, .05, .26), M, r=(0, rad(14), 0), bev=.024)
    box((-.03, 0, .27), (.5, .46, .07), RED, bev=.03); box((.36, 0, .75), (.06, .42, .75), RED, r=(0, rad(14), 0), bev=.028); group(q, (-.35, -.75, 0), (0, 0, rad(62)))
    return (.1, 0, .82), 8.6, 0, 13
def diff():
    b = now(); ax = (1, 0, 0)
    gear((-.55, 0, 1.05), ax, .93, .26, 38, STEEL, .07, .16, .62); lathe([(0, 0), (.62, 0), (.64, .03), (.64, .6), (.55, .68), (.33, .74), (.30, .78), (.30, 1.12), (.2, 1.12), (.2, .7), (0, .7)], DARK, (-.35, 0, 1.05), ax)
    lathe([(.2, 0), (.3, 0), (.3, .4), (.2, .4), (.2, 0)], DARK, (-.95, 0, 1.05), ax, .01)
    for i in range(10): t = i * pi / 5; bolt((-.29, .73 * cos(t), 1.05 + .73 * sin(t)), ax, .055, STEEL)
    for i in range(8): t = i * pi / 4 + .2; box((.0, .635 * cos(t), 1.05 + .635 * sin(t)), (.34, .16, .04), GOLD, r=(t - pi / 2, 0, 0), bev=.015)
    for i in range(8): t = i * pi / 4; bolt((.345, .44 * cos(t), 1.05 + .44 * sin(t)), ax, .04, STEEL)
    group(b, (-.35, 0, 0), (0, 0, rad(-52)))
    for i in range(5): # clutch plates
        m = STEEL if i % 2 else GOLD; z = .02 + i * .055; ring((1.05 + .05 * i, -.7 - .03 * i, z), (1.05 + .05 * i, -.7 - .03 * i, z + .045), .5, .3, m, .008)
        for k in range(8): t = k * pi / 4 + i * .3; box((1.05 + .05 * i + .53 * cos(t), -.7 - .03 * i + .53 * sin(t), z + .022), (.1, .13, .045), m, r=(0, 0, t), bev=.008)
    b = now(); gear((0, 0, 0), (0, 0, 1), .30, .34, 13, STEEL, .07, .5, .3); cyl((0, 0, .34), (0, 0, 1.0), .15, STEEL); group(b, (-.75, -1.2, .37), (rad(90), 0, rad(70)))
    return (.12, -.2, .85), 7.6, 6, 17
def silencer():
    b = now(); v, f = [], []; N = 72
    def ov(t, s=1): return (.62 * s * math.copysign(abs(cos(t)) ** .75, cos(t)), .40 * s * math.copysign(abs(sin(t)) ** .75, sin(t)))
    prof = [(-1.25, 0), (-1.25, .93), (-1.22, .99), (-1.16, 1), (-1.13, .985), (1.13, .985), (1.16, 1), (1.22, .99), (1.25, .93), (1.25, 0)]
    for x, s in prof: v += [(x, *ov(2 * pi * i / N, s)) for i in range(N)]
    for k in range(len(prof) - 1):
        for i in range(N): j = (i + 1) % N; f.append((k * N + i, k * N + j, k * N + N + j, k * N + N + i))
    mesh(v, f, STEEL); box((0, -.60, .06), (.7, .03, .22), DARK, bev=.01); box((-.12, -.618, .06), (.3, .01, .05), ORANGE, bev=0); box((.17, -.618, .06), (.12, .01, .05), WHITE, bev=0)
    for y in (-.22, .22): cyl((1.2, y, -.05), (1.75, y, -.05), .15, TI); lathe([(.15, 0), (.19, .02), (.2, .5), (.215, .52), (.2, .54), (.18, .5), (.165, .05)], STEEL, (1.62, y, -.05), (1, 0, 0)); cyl((1.7, y, -.05), (1.9, y, -.05), .15, BLACK)
    pipe([(-1.15, 0, 0), (-1.6, 0, 0), (-2.0, .1, .1), (-2.4, .5, .12), (-2.9, .7, .1)], .15, STEEL); ring((-1.28, 0, 0), (-1.22, 0, 0), .2, .14, STEEL, .01)
    for x in (-.8, .8): pipe([(x, .1, .38), (x, .1, .55), (x + .1, .1, .62), (x + .3, .1, .62)], .035, STEEL)
    group(b, (.1, 0, .62), (0, 0, rad(38))); return (.05, -.05, .55), 9.0, 8, 17
def head_flange(n, x0, dx, y, z, m, w=.42, h=.5): 
    box((x0 + dx * (n - 1) / 2, y, z), (dx * (n - 1) + w + .12, .06, .12), m, bev=.02)
    for i in range(n):
        x = x0 + dx * i; ring((x, y - .03, z), (x, y + .03, z), .2, .145, m, .006)
        for s in (-1, 1): box((x + s * .14, y, z + s * .15), (.15, .055, .15), m, bev=.02); bolt((x + s * .15, y - .03, z + s * .17), (0, -1, 0), .035, DARK)
def headers(full=False):
    b = now(); dx = .5; H = mat('heat', (.72, .55, .38), 1, .2, .04, 40)
    for g in range(2):
        cx = -1.25 + g * 1.5 + dx; col = (cx + .25 + .2 * (1 - g), -1.05 - .0 * g, -.95)
        for i in range(3):
            x = -1.25 + (g * 3 + i) * dx; t = 2 * pi * i / 3 + .6
            pipe([(x, 0, 0), (x, -.32, .02), (x, -.62, -.02 - .05 * i), (x + (col[0] - x) * .25, -.95 + .1 * i, -.18), (col[0] + .1 * cos(t), col[1] + .1 * sin(t), -.5), (col[0] + .085 * cos(t), col[1] + .085 * sin(t), -.72), (col[0] + .06 * cos(t), col[1] + .06 * sin(t), col[2])], .098, H if i != 1 else TI, fill=False)
        lathe([(.19, 0), (.2, .02), (.2, .12), (.13, .36), (.13, .5)], STEEL, (col[0], col[1], col[2] + .12), (0, 0, -1)); pipe([(col[0], col[1], -1.25), (col[0], col[1], -1.45), (col[0] + .1, col[1] + .05, -1.62), (col[0] + .5, col[1] + .1, -1.68), (2.2, col[1] + .1 + .3 * g, -1.68)], .13, STEEL); ring((2.15, col[1] + .1 + .3 * g, -1.68), (2.22, col[1] + .1 + .3 * g, -1.68), .2, .13, STEEL)
    head_flange(6, -1.25, dx, 0, 0, STEEL); group(b, (0, .4, 1.9)); return (.25, -.25, 1.05), 9.3, 14, 12
def exhaust():
    b = now(); Y = [0, .32]
    for k, y in enumerate(Y):
        pipe([(-3.2, y, .3), (-2.6, y, .3), (-1.9, y, .3), (-1.2, y, .3)], .1, TI); pipe([(-.2, y, .3), (.4, y, .3), (.9, y + .1, .34), (1.4, y + .3, .55), (1.9, y + .2, .52)], .1, TI)
        ring((-2.62, y, .3), (-2.52, y, .3), .16, .1, STEEL); ring((.28, y, .3), (.36, y, .3), .16, .1, STEEL)
        for i in range(3): pipe([(-3.15, y, .3), (-3.45, y + .1 * (i - 1), .34), (-3.75, y + .2 * (i - 1), .55), (-3.95, y + .25 * (i - 1) + .1 * k, .95)], .062, TI)
    box((-.7, .16, .3), (1.15, .66, .34), STEEL, bev=.15); box((2.55, .42, .5), (1.35, .95, .55), STEEL, bev=.24); box((2.5, -.07, .55), (.42, .02, .14), ORANGE, bev=.005)
    box((-3.97, .21, 1.0), (.1, 1.5, .3), STEEL, r=(0, rad(-20), 0), bev=.02)
    for y in (.2, .52): lathe([(.1, 0), (.15, .02), (.16, .45), (.175, .47), (.16, .49), (.14, .45), (.1, .05)], STEEL, (3.2, y, .42), (1, 0, 0)); cyl((3.2, y, .42), (3.4, y, .42), .1, BLACK)
    group(b, (.35, 0, 0), (0, 0, rad(33))); return (.45, 0, .42), 10.6, 2, 22
def manifold(itb=False):
    b = now(); dx = .5
    if not itb:
        v = [(-1.62, 0), (-1.55, .24), (-1.4, .3), (1.55, .3), (1.68, .24), (1.72, 0)]; lathe([(r, x) for x, r in v], BLACK, (0, -.95, .62), (1, 0, 0))
        for x in (-1.45, 1.5): ring((x, -.95, .62), (x + .04, -.95, .62), .315, .28, BLACK)
        for i in range(6): x = -1.25 + i * dx; pipe([(x, 0, 0), (x, -.22, .05), (x, -.42, .28), (x, -.58, .62), (x, -.8, .82), (x, -.98, .75)], .135, BLACK); ring((x, -.12, .02), (x, -.04, 0), .165, .13, BLACK)
        cyl((-1.55, -.95, .62), (-1.95, -.95, .62), .22, BLACK); ring((-2.1, -.95, .62), (-1.92, -.95, .62), .27, .2, ALU, .015); ring((-2.13, -.95, .62), (-2.1, -.95, .62), .24, .2, RED); cyl((-2.0, -.95, .62), (-1.99, -.95, .62), .2, GOLD)
        head_flange(6, -1.25, dx, 0, 0, BLACK); cyl((-1.5, -.2, .36), (1.5, -.2, .36), .055, ALU)
        for i in range(6): cyl((-1.25 + i * dx, -.2, .34), (-1.25 + i * dx, -.1, .12), .04, ORANGE); box((-1.25 + i * dx, -.22, .47), (.12, .14, .12), BLACK, bev=.02)
        box((.1, -.95, .93), (1.5, .14, .02), ALU, bev=.005); group(b, (.1, .5, .32)); return (.05, 0, .72), 8.4, 150, 30
    head_flange(6, -1.25, dx, 0, 0, ALU)
    for i in range(6):
        x = -1.25 + i * dx; ring((x, -.5, .1), (x, 0, 0), .185, .14, CAST, .015); box((x, -.36, .08), (.36, .24, .4), CAST, bev=.05); ring((x, -.56, .11), (x, -.5, .1), .2, .14, ALU, .01)
        lathe([(.145, 0), (.16, .02), (.16, .42), (.18, .55), (.235, .63), (.25, .63), (.25, .60), (.2, .52), (.175, .42), (.175, 0)], ALU, (x, -.56, .11), (0, -1, .16)); cyl((x, -.52, .1), (x, -.535, .1), .14, GOLD)
        cyl((x, -.38, .27), (x, -.3, .55), .045, ORANGE); box((x, -.3, .62), (.12, .13, .14), BLACK, bev=.02)
        bolt((x + .19, -.36, .2), (0, -1, 0), .03, DARK)
    cyl((-1.6, -.29, .5), (1.6, -.29, .5), .06, RED); cyl((-1.62, -.36, -.05), (1.7, -.36, -.05), .03, STEEL); lathe([(.05, 0), (.2, 0), (.2, .05), (.05, .05)], ALU, (1.62, -.36, -.05), (1, 0, 0)); pipe([(1.65, -.55, -.05), (1.75, -1.0, -.12), (2.2, -1.3, -.3), (2.9, -1.2, -.32)], .025, BLACK)
    group(b, (0, .35, .42)); return (.05, 0, .5), 7.6, 24, 20
def itb(): return manifold(True)
def cam(at, rot, m, phase=0):
    b = now(); cyl((-1.9, 0, 0), (1.9, 0, 0), .105, m)
    for c in range(6):
        x = -1.62 + c * .6; cyl((x + .23, 0, 0), (x + .38, 0, 0), .17, STEEL, bev=.012)
        for s in (-.13, .10):
            t0 = phase + (0, 4, 2, 5, 1, 3)[c] * pi / 3; pr = []
            for i in range(72):
                a = 2 * pi * i / 72; d = abs(math.remainder(a, 2 * pi)); lift = .135 * (.5 + .5 * cos(min(1, d / 1.15) * pi)); pr.append(((.165 + lift) * cos(a + t0), (.165 + lift) * sin(a + t0)))
            v = [(q, *p) for q in (x + s, x + s + .115) for p in pr]; f = [(i, (i + 1) % 72, 72 + (i + 1) % 72, 72 + i) for i in range(72)] + [tuple(range(72)), tuple(range(72, 144))]; mesh(v, f, STEEL, bev=.008)
    cyl((-2.05, 0, 0), (-1.85, 0, 0), .2, STEEL, bev=.015); ring((-2.22, 0, 0), (-2.05, 0, 0), .15, .07, m); cyl((1.88, 0, 0), (2.0, 0, 0), .15, STEEL); return group(b, at, rot)
def cams():
    cam((0, .42, .32), (.2, 0, rad(24)), DARK); cam((.05, -.5, .32), (.9, 0, rad(24)), DARK, .8); return (0, -.05, .22), 7.6, 0, 25
def head():
    b = now(); box((0, 0, .5), (3.5, 1.05, .8), CAST, bev=.05); box((0, 0, .07), (3.6, 1.12, .1), ALU, bev=.012); box((0, 0, .93), (3.55, 1.1, .09), ALU, bev=.012); box((0, 0, .96), (3.3, .82, .08), DARK, bev=.02)
    for i in range(6):
        x = -1.4 + i * .56; 
        for s in (-1, 1): ring((x, -.56, .47), (x, -.50, .47), .2, .15, ALU, .008) if s < 0 else None; bolt((x + s * .2, -.53, .47 + s * .19), (0, -1, 0), .035, DARK)
        cyl((x, -.555, .47), (x, -.45, .47), .15, BLACK)
        for y in (-.27, .27):
            box((x + .28, y, 1.02), (.1, .24, .12), ALU, bev=.025); [bolt((x + .28, y + s * .08, 1.08), (0, 0, 1), .028, DARK) for s in (-1, 1)]
            for s in (-.09, .09): cyl((x + s, y, .97), (x + s, y, 1.04), .085, STEEL, bev=.012)
        cyl((x, 0, .97), (x, 0, 1.03), .09, BLACK); cyl((x, 0, 1.0), (x, 0, 1.12), .04, WHITE)
    for y in (-.27, .27): cyl((-1.75, y, 1.13), (1.7, y, 1.13), .055, STEEL); [cyl((-1.4 + i * .56 + s - .035, y, 1.15 + .02 * (i % 2)), (-1.4 + i * .56 + s + .035, y, 1.15 + .02 * (i % 2)), .11, STEEL) for i in range(6) for s in (-.09, .09)]
    for y in (-.27, .27): gear((-1.92, y, 1.13), (1, 0, 0), .2, .07, 22, DARK, .035)
    group(b, (0, 0, .0), (0, 0, rad(30))); return (0, 0, .55), 8.2, 0, 26
def driveshaft():
    b = now(); cyl((-2.1, 0, 0), (2.1, 0, 0), .26, CARBON); 
    for s in (-1, 1):
        cyl((s * 1.95, 0, 0), (s * 2.3, 0, 0), .285, ALU, .285 if s < 0 else .285, bev=.02); cyl((s * 2.28, 0, 0), (s * 2.42, 0, 0), .2, ALU)
        for y in (-1, 1): box((s * 2.55, y * .2, 0), (.38, .1, .26), ALU, bev=.045)
        cyl((s * 2.62, -.27, 0), (s * 2.62, .27, 0), .085, STEEL); cyl((s * 2.62, 0, -.27), (s * 2.62, 0, .27), .085, STEEL)
        for z in (-1, 1): box((s * 2.69, 0, z * .2), (.38, .26, .1), ALU, bev=.045)
        cyl((s * 2.86, 0, 0), (s * 2.96, 0, 0), .36, ALU, bev=.02); [bolt((s * 2.86, .28 * cos(i * pi / 2 + .78), .28 * sin(i * pi / 2 + .78)), (-s, 0, 0), .05, DARK) for i in range(4)]
    box((.0, 0, .262), (.8, .14, .006), ORANGE, bev=0); group(b, (0, 0, .38), (0, 0, rad(33))); return (0, 0, .3), 10.6, 0, 20
def spring(x, y, h, r, m, turns, at=0): 
    helix(r, h, turns, .062, m, (x, y, at + .062), pitch=lambda t: t + .055 * sin(2 * pi * t) * -1)
def springs():
    for x, y, h, r in ((-1.15, .15, 1.45, .5), (.0, .65, 1.45, .5), (.35, -.65, 1.05, .42), (1.4, .1, 1.05, .42)): spring(x, y, h, r, RED, 6 if h > 1.2 else 5)
    return (.1, 0, .66), 7.8, 4, 17
def coil(x, y, h, front):
    b = now(); cyl((0, 0, .15), (0, 0, 1.15), .19, STEEL); helix(.195, .6, 22, .012, STEEL, (0, 0, .5)); ring((0, 0, .72), (0, 0, .82), .36, .19, BLUE, .015); ring((0, 0, .62), (0, 0, .70), .33, .19, BLUE, .015)
    for i in range(12): t = i * pi / 6; box((.345 * cos(t), .345 * sin(t), .77), (.05, .06, .1), BLUE, r=(0, 0, t), bev=.008)
    spring(0, 0, h - .98, .3, GOLD if False else BLUE, 6.5, .8); cyl((0, 0, 1.1), (0, 0, h + .1), .07, STEEL); lathe([(.05, 0), (.34, 0), (.36, .04), (.30, .1), (.05, .12)], DARK, (0, 0, h - .06))
    cyl((0, 0, h + .05), (0, 0, h + .15), .42, ALU, bev=.015); [bolt((.32 * cos(t), .32 * sin(t), h + .15), (0, 0, 1), .045, DARK) for t in (0.3, 2.4, 4.5)]; cyl((0, 0, h + .15), (0, 0, h + .3), .06, STEEL); cyl((0, 0, h + .3), (0, 0, h + .4), .075, ORANGE)
    if front: box((0, -.0, .24), (.46, .46, .4), CAST, bev=.06); box((0, -.3, .24), (.12, .3, .34), CAST, bev=.03); [cyl((-.1, -.34, z), (.1, -.34, z), .05, DARK) for z in (.14, .34)]
    else: cyl((-.16, 0, .12), (.16, 0, .12), .15, RUBBER); cyl((-.19, 0, .12), (.19, 0, .12), .07, STEEL)
    return group(b, (x, y, 0), (0, 0, rad(-20)))
def coilovers():
    for x, y, h, fr in ((-1.35, .1, 2.35, 1), (-.45, .45, 2.35, 1), (.5, -.05, 2.05, 0), (1.35, .3, 2.05, 0)): coil(x, y, h, fr)
    return (0, .1, 1.24), 9.8, 4, 8
# ---- the intake, the timing drive and the water pump
def pleats(a, b, r1, r2, n, deep, m):
    v, f = [], []; a, b = Vector(a), Vector(b); L = (b - a).length; K = 2 * n
    for s in (0, 1):
        for i in range(K): t = i * 2 * pi / K; R = (r2 if s else r1) - deep * (i % 2) * (r2 / r1 if s else 1); v.append((R * cos(t), R * sin(t), L * s))
    for i in range(K): j = (i + 1) % K; f.append((i, j, K + j, K + i))
    return done(mesh(v, f, m, a, b - a), m, smooth=False)
def clamp(a, b, r): ring(a, b, r + .018, r - .01, STEEL, .004)
def conefilter():
    b = now(); pleats((0, 0, 0), (1.5, 0, 0), .78, .5, 46, .09, RED)
    for x, r in ((.05, .79), (.5, .705), (1.0, .61), (1.45, .52)): ring((x, 0, 0), (x + .025, 0, 0), r + .012, r - .02, STEEL, .004)
    lathe([(0, .16), (.2, .17), (.46, .12), (.54, .05), (.54, 0), (0, 0)], ALU, (1.48, 0, 0), (1, 0, 0), .01); lathe([(.3, 0), (.84, 0), (.84, .12), (.62, .2), (.46, .24), (.46, .46), (.3, .46)], RUBBER, (.06, 0, 0), (-1, 0, 0), .02)
    clamp((-.3, 0, 0), (-.2, 0, 0), .46); pipe([(-.3, 0, 0), (-.8, 0, 0), (-1.35, 0, 0), (-1.75, .1, 0), (-1.95, .55, 0), (-1.95, 1.1, 0), (-1.95, 1.5, 0)], .38, ALU, res=24)
    ring((-1.95, 1.2, 0), (-1.95, 1.75, 0), .44, .36, BLUE, .02); clamp((-1.95, 1.25, 0), (-1.95, 1.34, 0), .44); clamp((-1.95, 1.6, 0), (-1.95, 1.69, 0), .44)
    cyl((-1.0, 0, .3), (-1.0, 0, .52), .09, ALU); bolt((-.25, .0, .47), (0, 1, 0), .05)
    group(b, (.2, 0, .84), (0, 0, rad(-24))); return (.0, .2, .72), 8.2, 8, 20
def throttlebody():
    BENCH.append(1)
    b = now(); ring((0, 0, 0), (0, .8, 0), .74, .62, ALU, .02); ring((0, -.16, 0), (0, .02, 0), .8, .62, ALU, .02)
    v = (1.72, .14, 1.72); q = box((0, .84, 0), v, ALU, bev=.05); c = cyl((0, .5, 0), (0, 1.2, 0), .62, ALU, bev=0); x = q.modifiers.new('h', 'BOOLEAN'); x.object = c; x.operation = 'DIFFERENCE'; c.hide_render = True
    cyl((0, .36, 0), (0, .385, 0), .61, GOLD).rotation_euler = (pi / 2 - rad(34), 0, 0); cyl((-.98, .37, 0), (1.02, .37, 0), .055, STEEL); [bolt((x, .36, 0), (0, -1, .6), .045, DARK) for x in (-.2, .2)]
    for x in (-.7, .7):
        for z in (-.7, .7): bolt((x, .77, z), (0, -1, 0), .075, STEEL)
    box((.98, .37, 0), (.26, .5, .66), BLACK, bev=.05); box((1.0, .37, .42), (.16, .3, .24), GREY, bev=.03); cyl((-.92, .37, 0), (-1.0, .37, 0), .34, STEEL); ring((-1.0, .37, 0), (-1.06, .37, 0), .36, .2, DARK, .01); bolt((-1.0, .37, 0), (-1, 0, 0), .09, STEEL)
    pipe([(-.95, .2, .3), (-.98, .0, .55), (-1.12, -.42, .55), (-1.35, -.85, .1), (-1.45, -1.0, -.55), (-1.15, -1.25, -.83), (-.6, -1.35, -.83), (-.1, -1.15, -.83), (.1, -.85, -.83)], .035, RUBBER); cyl((.1, -.85, -.83), (.13, -.78, -.83), .05, STEEL)
    group(b, (0, 0, .87), (0, 0, rad(-26))); return (-.14, 0, .82), 6.8, 0, 15
def extrude(poly, h, m, bev=.02, at=(0, 0, 0), axis=(0, 0, 1), seg=3): # a plate of any outline, its thickness along +z
    k = len(poly); v = [(x, y, 0) for x, y in poly] + [(x, y, h) for x, y in poly]
    f = [tuple(range(k))[::-1], tuple(range(k, 2 * k))] + [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)]
    o = mesh(v, f, m, at, axis, bev); 
    if bev: o.modifiers[0].segments = seg
    if tuple(axis) == (0, 0, 1): o.rotation_euler = (0, 0, 0) # the tracker turns this one half round
    return o
def rounded(poly, r, n=6): # its corners rounded; r = one radius or one for each corner
    out = []; k = len(poly)
    for i, q in enumerate(poly):
        R = r[i] if isinstance(r, (list, tuple)) else r; q = Vector(q); a = Vector(poly[i - 1]) - q; b = Vector(poly[(i + 1) % k]) - q
        if not R: out.append(tuple(q)); continue
        R = min(R, a.length * .49, b.length * .49); a, b = q + a.normalized() * R, q + b.normalized() * R
        out += [tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * q + t * t * b) for t in (j / n for j in range(n + 1))]
    return out
def cut(o, *tools): # holes; the tools are not drawn
    for c in tools:
        x = o.modifiers.new('h', 'BOOLEAN'); x.object = c; x.operation = 'DIFFERENCE'; x.solver = 'EXACT'; c.hide_render = True
        while o.modifiers.find(x.name) > 0: bpy.context.view_layer.objects.active = o; bpy.ops.object.modifier_move_up(modifier=x.name)
    return o
def rest(e): # lower or lift the group until it lies on the bench
    bpy.context.view_layer.update(); g = bpy.context.evaluated_depsgraph_get(); low = 9
    for o in e.children_recursive:
        if o.type == 'MESH' and not o.hide_render: q = o.evaluated_get(g); low = min([low] + [(q.matrix_world @ v.co).z for v in q.data.vertices])
    e.location.z -= low; return e
def loop(points, step): # a smooth closed line through the points, in even steps, with its normals to the inside
    k = len(points); fine = []
    for i in range(k):
        a, b, c, d = (Vector(points[(i + j) % k]) for j in (-1, 0, 1, 2))
        for s in range(200):
            t = s / 200; fine.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    at = [0.]
    for i in range(len(fine)): at.append(at[-1] + (fine[(i + 1) % len(fine)] - fine[i]).length)
    n = round(at[-1] / step); out = []; j = 0
    for i in range(n):
        s = i * at[-1] / n
        while at[j + 1] < s: j += 1
        p, q = fine[j], fine[(j + 1) % len(fine)]; out.append(p.lerp(q, (s - at[j]) / (at[j + 1] - at[j])))
    area = sum(out[i - 1].x * out[i].y - out[i].x * out[i - 1].y for i in range(n)); sign = 1 if area > 0 else -1
    return [(p, Vector((-(out[(i + 1) % n] - out[i - 1]).y, (out[(i + 1) % n] - out[i - 1]).x)).normalized() * sign) for i, p in enumerate(out)]
def toothbelt(points, width, pitch=.16, thick=.035, tooth=.06): # stands on its edge: round teeth inside, smooth and printed outside
    step = pitch / 10; line = loop(points, step); line = line[:len(line) // 10 * 10]; n = len(line); v, f = [], []
    shape = (0, 0, 0, .45, .9, 1, 1, .9, .45, 0)
    for i, (p, q) in enumerate(line):
        a, b = p - q * thick, p + q * tooth * shape[i % 10]
        v += [(a.x, a.y, 0), (b.x, b.y, 0), (b.x, b.y, width), (a.x, a.y, width)]
    for i in range(n): j = (i + 1) % n; f += [(4 * i + k, 4 * i + (k + 1) % 4, 4 * j + (k + 1) % 4, 4 * j + k) for k in range(4)]
    o = mesh(v, f, mat('belt', (.014, .014, .016), 0, .55, .12, 240)); o.rotation_euler = (0, 0, 0)
    ink = mat('ink', (.42, .43, .45), 0, .6) # the print on its back: lines of small marks, no letters
    v, f = [], []; seed = 7
    for i in range(0, n - 3):
        if (i // 62) % 3 == 2 or i % 62 > 47: continue
        for r in range(4):
            seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
            if (i * 2 + r) % 9 == 0 or seed % 7 == 0: continue
            z = width * (.2 + .18 * r); h = width * (.07 if seed & 64 else .1); k = len(v)
            for u, (p, q) in ((0, line[i]), (.62, line[i])):
                t = Vector((q.y, -q.x)) * u * step; a = p - q * (thick + .0015) + t; v += [(a.x, a.y, z), (a.x, a.y, z + h)]
            f.append((k, k + 1, k + 3, k + 2))
    d = bpy.data.meshes.new('ink'); d.from_pydata(v, [], f); q = bpy.data.objects.new('ink', d); bpy.context.collection.objects.link(q); d.materials.append(ink); return o
RAW = lambda: mat('raw', (.36, .365, .375), 1, .46, .35, 150); SEAL = lambda: mat('seal', (.30, .028, .012), 0, .5); BORE = lambda: mat('bore', (.16, .165, .17), 1, .42)
def roller(w=.46, r=.5, m=None, seal=None, flange=0): # an idler on its bearing, along +z from 0 to w
    b = now(); lathe([(r * .74, .03), (r * .78, 0), (r * .96, 0), (r, .025), (r, w - .025), (r * .96, w), (r * .78, w), (r * .74, w - .03), (r * .74, .03)], m or STEEL, n=128)
    for z in ((0, w) if flange else ()): ring((0, 0, z - .03 if z else 0), (0, 0, z if z else .03), r + flange, r * .8, m or STEEL, .008)
    ring((0, 0, .05), (0, 0, w - .05), r * .745, r * .40, seal or SEAL(), .006); ring((0, 0, .04), (0, 0, w - .04), r * .60, r * .565, BLACK, .002)
    ring((0, 0, .02), (0, 0, w - .02), r * .42, r * .2, STEEL, .01); cyl((0, 0, .06), (0, 0, w - .06), r * .2, BORE(), bev=0); return b
def cogged(w=.46, r=.42, teeth=17): # the one that runs on the toothed side
    b = now(); pr = []
    for i in range(teeth):
        for q, d in ((-.5, 0), (-.3, 0), (-.22, .6), (-.16, 1), (0, 1), (.16, 1), (.22, .6), (.3, 0)): t = (i + q) * 2 * pi / teeth; R = r - .065 * (1 - d); pr.append((R * cos(t), R * sin(t)))
    o = extrude(pr, w, ALU, 0); c = cyl((0, 0, -.1), (0, 0, w + .1), r * .66, ALU, bev=0); cut(o, c)
    ring((0, 0, .03), (0, 0, w - .03), r * .665, r * .44, BLACK, .006); ring((0, 0, .0), (0, 0, w), r * .45, r * .22, STEEL, .01); cyl((0, 0, .06), (0, 0, w - .06), r * .22, BORE(), bev=0); return b
def screw(L=.9, r=.075, m=None): # a flanged bolt, its head at the origin, the thread along -z
    b = now(); m = m or mat('zinc', (.62, .56, .40), 1, .3, .05, 90); cyl((0, 0, 0), (0, 0, .11), r * 1.45, m, bev=.014, n=6); cyl((0, 0, -.03), (0, 0, .01), r * 1.9, m, bev=.01)
    cyl((0, 0, -L * .5), (0, 0, 0), r, m, bev=0); pts = []; n = int(L * .55 / .034)
    for i in range(n): pts += [(r * .84, -L + i * .034), (r * 1.02, -L + (i + .5) * .034)]
    lathe([(0, -L), (r * .7, -L)] + pts + [(r, -L + n * .034)], m, n=32); return b
def oilseal(r=.3, m=None): b = now(); ring((0, 0, 0), (0, 0, .16), r, r * .86, BLACK, .012); ring((0, 0, .02), (0, 0, .13), r * .87, r * .64, m or SEAL(), .02); ring((0, 0, .05), (0, 0, .15), r * .67, r * .6, BLACK, .01); return b
def hydraulic(): # the damper that pushes the tensioner: a cast body with two ears, the rod out of its top; stands along +z
    b = now(); body = cyl((0, 0, 0), (0, 0, .92), .25, RAW(), bev=.03); ring((0, 0, .9), (0, 0, .97), .235, .1, DARK, .01); cyl((0, 0, .9), (0, 0, 1.28), .085, STEEL, bev=.03); ring((0, 0, .95), (0, 0, 1.02), .15, .08, BLACK, .015)
    for z, x in ((.2, .36), (.68, -.36)):
        e = extrude(rounded([(-.2, -.17), (.2, -.17), (.2, .17), (-.2, .17)], .16), .2, RAW(), .025, (x, .1, z), (0, -1, 0)); cyl((x, .105, z), (x, -.107, z), .075, BORE(), bev=0); ring((x, -.1, z), (x, -.112, z), .12, .072, ALU, .003)
    return b
def arm(): # the tensioner: a forged lever with the roller on one end and a pivot on the other, lies along x
    b = now(); o = extrude(rounded([(-.34, -.36), (.1, -.42), (.95, -.2), (1.16, -.2), (1.16, .2), (.95, .2), (.2, .46), (-.34, .36)], [.3, .2, .12, .18, .18, .12, .2, .3], 8), .15, RAW(), .03)
    ring((1.0, 0, -.06), (1.0, 0, .3), .19, .085, RAW(), .02); cyl((1.0, 0, -.05), (1.0, 0, .29), .086, BORE(), bev=0); lug = box((.48, .36, .16), (.26, .2, .3), RAW(), r=(0, 0, rad(-20)), bev=.04)
    g = roller(.46, .5); group(g, (0, 0, .17)); c = now(); screw(.5, .1, DARK); group(c, (0, 0, .64)); return b
def bench(): # a dark steel bench with the marks of work on it, in place of the bare floor
    m = mat('bench', (.07, .08, .10), .75, .36, .10, 9); n = m.node_tree; b = n.nodes['Principled BSDF']; co = n.nodes.new('ShaderNodeTexCoord')
    mp = n.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (.5, 26, 1); t = n.nodes.new('ShaderNodeTexNoise'); t.inputs['Scale'].default_value = 3; t.inputs['Detail'].default_value = 8
    r = n.nodes.new('ShaderNodeMapRange'); r.inputs['To Min'].default_value = .26; r.inputs['To Max'].default_value = .5
    n.links.new(co.outputs['Object'], mp.inputs[0]); n.links.new(mp.outputs[0], t.inputs[0]); n.links.new(t.outputs['Fac'], r.inputs['Value']); [n.links.remove(l) for l in list(b.inputs['Roughness'].links)]; n.links.new(r.outputs[0], b.inputs['Roughness']); return m
def standing(b, x, y, r, yaw): # a roller on its rim, its face to `yaw`
    return group(b, (x, y, r), (rad(90), 0, rad(yaw)))
def timingchain(): return timingkit(True)
LOOP = [(-2.3, .2), (-2.35, 1.15), (-1.3, 1.75), (0, 1.55), (1.3, 1.75), (2.35, 1.15), (2.3, .2), (1.65, -.1), (1.3, .45), (.7, .85), (0, .72), (-.7, .85), (-1.3, .45), (-1.65, -.1)]
def timingkit(chain=False):
    BENCH.append(1)
    if not chain:
        toothbelt(LOOP, .52)
        g = arm(); rest(group(g, (-1.3, -.55, .5), (Matrix.Rotation(rad(-20), 3, 'Z') @ Matrix.Rotation(rad(90), 3, 'X') @ Matrix.Rotation(rad(24), 3, 'Z')).to_euler()))
        standing(roller(.46, .5, None, mat('sealblue', (.015, .05, .22), .1, .4), .045), .62, -.42, .545, 14); standing(cogged(), 1.72, -.62, .42, 26)
        g = hydraulic(); group(g, (-.08, .22, .0), (0, 0, rad(-20)))
    else:
        L = loop(LOOP, .145); L = L[:len(L) // 2 * 2]; plate = mat('plate', (.20, .205, .22), 1, .3, .05, 120)
        for i, (p, q) in enumerate(L):
            a = L[(i + 1) % len(L)][0]; cyl((p.x, p.y, 0), (p.x, p.y, .40), .026, STEEL, bev=.004, n=12)
            for z in (.07, .24): cyl((p.x, p.y, z), (p.x, p.y, z + .1), .046, STEEL, bev=.004, n=16)
            d = (a - p); w = Vector((-d.y, d.x)).normalized(); d = d.normalized()
            for z in ((.025, .175, .355) if i % 2 else (.045, .2, .335)):
                out = [p + d * u + w * v for u, v in ((-.055, -.03), (-.03, -.055), (.03, -.055), (d.length * .0725, -.035), (.115, -.055), (.175, -.055), (.2, -.03), (.2, .03), (.175, .055), (.115, .055), (.0725, .035), (.03, .055), (-.03, .055), (-.055, .03))]
                extrude([tuple(o) for o in out], .018, plate, 0, (0, 0, z))
        def sprocket(r, n, holes):
            b = now(); m = mat('alusat', (.55, .56, .58), 1, .34, .06, 140) if holes else STEEL; pr = []
            for i in range(n):
                for q, d in ((-.5, 0), (-.36, .05), (-.24, .35), (-.1, 1), (.1, 1), (.24, .35), (.36, .05)): t = (i + q) * 2 * pi / n; pr.append(((r - .03 + .1 * d) * cos(t), (r - .03 + .1 * d) * sin(t)))
            at = lambda i, k: (r * k * cos(i * 2 * pi / holes), r * k * sin(i * 2 * pi / holes)); drill = lambda x, y, q: cyl((x, y, -.3), (x, y, .7), q, m, bev=0)
            T = [drill(0, 0, r * .24)] + [drill(*at(i, .58), r * .17) for i in range(holes)]
            for z in (.05, .22): cut(extrude(pr, .075, m, 0, (0, 0, z)), *T)
            cut(cyl((0, 0, .04), (0, 0, .305), r * .86, m, bev=.01), *T); ring((0, 0, -.03), (0, 0, .36), r * .36, r * .235, m, .012)
            if holes: [(lambda x, y: bolt((x, y, .30), (0, 0, 1), .035, DARK))(*at(i + .5, .58)) for i in range(holes)]
            return b
        standing(sprocket(.58, 26, 6), -.95, -.45, .655, -16); standing(sprocket(.58, 26, 6), .38, -.35, .655, 10); standing(sprocket(.32, 14, 0), 1.45, -.75, .395, 26)
        for x, y, a in ((.15, .28, 4), (-1.5, -1.02, 48)): # the guides: a dark rail on a light back
            g = now(); R = 3.2; arc = lambda r0, r1, s: [(r0 * sin(t), r0 * cos(t) - R) for t in [(-s + 2 * s * i / 20) for i in range(21)]] + [(r1 * sin(t), r1 * cos(t) - R) for t in [(s - 2 * s * i / 20) for i in range(21)]]
            extrude(arc(R, R + .07, .27), .34, mat('nylon', (.16, .07, .025), 0, .4), .015); extrude(arc(R - .13, R, .25), .2, RAW(), .02, (0, 0, .07)); group(g, (x, y, 0), (0, 0, rad(a)))
        g = now(); hydraulic(); group(g, (2.15, -.55, .25), (rad(90), 0, rad(-70)), .8)
    for i, (x, y, a) in enumerate(((1.0, -1.2, 66), (1.02, -1.52, 78))): g = screw(.72, .07); group(g, (x, y, .13), (rad(90), 0, rad(a)))
    for i, (x, y) in enumerate(((-.42, -1.5), (.12, -1.28)) if not chain else ((-.55, -1.45), (.02, -1.3))): group(oilseal(.25), (x, y, 0))
    return (.02, -.02, .34), 10.2, 0, 26
def ears(pts, r, hub): # the outline of a cast flange: a round one with an ear for each bolt
    out = []
    for i in range(180):
        t = i * 2 * pi / 180; R = hub
        for x, y in pts: # as far out as the ears reach in this direction
            d = math.hypot(x, y); a = math.atan2(y, x); c = cos(t - a); q = r * r - d * d * (1 - c * c)
            if c > 0 and q > 0: R = max(R, d * c + math.sqrt(q))
        out.append(R)
    out = [sum(out[(i + j) % 180] * w for j, w in zip(range(-4, 5), (1, 2, 3, 4, 5, 4, 3, 2, 1))) / 25 for i in range(180)]
    return [(R * cos(i * 2 * pi / 180), R * sin(i * 2 * pi / 180)) for i, R in enumerate(out)]
def waterpump(): # the nose along +z: a hub for the pulley, a ribbed cast body, the flange of the block, then the impeller that stands in the coolant
    BENCH.append(1); b = now(); zinc = mat('passivate', (.66, .58, .42), 1, .3, .03, 200); blue = mat('bluezinc', (.40, .58, .68), 1, .27, .06, 60)
    B = [(.92 * cos(rad(a)), .92 * sin(rad(a))) for a in (35, 100, 160, 218, 285, 338)]
    extrude(ears(B, .17, .76), .17, RAW(), .03)
    for x, y in B: ring((x, y, .165), (x, y, .20), .125, .07, ALU, .006); cyl((x, y, -.004), (x, y, .196), .072, BLACK, bev=0)
    lathe([(0, .15), (.70, .15), (.66, .22), (.42, .72), (.36, .9), (.36, 1.0), (.33, 1.02), (0, 1.02)], RAW(), bev=.012)
    for i in range(12): # ribs
        t = i * pi / 6; o = mesh([(x, y, z) for y in (-.022, .022) for x, z in ((.30, .15), (.75, .15), (.72, .25), (.43, .93), (.30, .93))], [(0, 1, 2, 3, 4), (9, 8, 7, 6, 5), (0, 5, 6, 1), (1, 6, 7, 2), (2, 7, 8, 3), (3, 8, 9, 4), (4, 9, 5, 0)], RAW(), bev=.012); o.rotation_euler = (0, 0, t)
    hub = lathe([(0, 1.06), (.60, 1.06), (.62, 1.075), (.62, 1.145), (.60, 1.16), (.33, 1.16), (.31, 1.18), (.31, 1.28), (.27, 1.30), (.25, 1.31), (0, 1.31)], zinc, n=128)
    for i in range(4):
        x, y = .47 * cos(i * pi / 2 + .5), .47 * sin(i * pi / 2 + .5); ring((x, y, 1.155), (x, y, 1.164), .078, .056, zinc, .003); cyl((x, y, 1.1), (x, y, 1.162), .057, BLACK, bev=0)
    pts = [] # the threaded nose
    for i in range(7): pts += [(.185, 1.315 + i * .046), (.226, 1.338 + i * .046)]
    lathe([(0, 1.31)] + pts + [(.19, 1.64), (.17, 1.66), (.13, 1.66), (.13, 1.63), (0, 1.63)], zinc, n=96); ring((0, 0, 1.0), (0, 0, 1.07), .25, .1, DARK)
    lathe([(0, 0), (.70, 0), (.70, -.05), (.665, -.06), (.665, -.12), (.70, -.13), (.70, -.2), (.62, -.24), (.34, -.34), (.3, -.42), (0, -.42)], ALU, bev=.006, n=128)
    bpy.ops.mesh.primitive_torus_add(major_radius=.685, minor_radius=.036, location=(0, 0, -.09), major_segments=128, minor_segments=16); done(bpy.context.object, mat('oring', (.01, .01, .012), 0, .35))
    cyl((0, 0, -1.02), (0, 0, -.4), .12, STEEL); ring((0, 0, -.5), (0, 0, -.42), .26, .12, BLACK, .01); lathe([(.1, -.72), (.17, -.72), (.24, -.93), (.24, -1.0), (.1, -1.0)], blue)
    lathe([(0, -1.0), (.66, -1.0), (.68, -.985), (.68, -.975), (.66, -.96), (0, -.96)], blue, n=128) # the plate behind the vanes, and the ring that ties their front
    lathe([(.43, -.62), (.47, -.60), (.52, -.60), (.66, -.66), (.68, -.69), (.67, -.70), (.64, -.685), (.52, -.63), (.47, -.63), (.43, -.62)], blue, n=128)
    for i in range(8):
        v, f = [], []; K = 14
        for k in range(K + 1):
            u = k / K; R = .22 + .445 * u; t = i * pi / 4 - .95 * u; top = -.80 + .17 * min(1, u * 2.2) - (.06 * max(0, u - .6) / .4)
            n = Vector((-sin(t), cos(t))) * .014
            for s in (-1, 1): v += [(R * cos(t) + s * n.x, R * sin(t) + s * n.y, -.97), (R * cos(t) + s * n.x, R * sin(t) + s * n.y, top)]
        for k in range(K): a, c = 4 * k, 4 * k + 4; f += [(a, a + 1, c + 1, c), (a + 2, c + 2, c + 3, a + 3), (a + 1, a + 3, c + 3, c + 1)]
        f += [(0, 2, 3, 1), (4 * K, 4 * K + 1, 4 * K + 3, 4 * K + 2)]; mesh(v, f, blue).rotation_euler = (0, 0, 0)
    e = group(b); e.rotation_euler = (Matrix.Rotation(rad(-46), 3, 'Z') @ Matrix.Rotation(rad(107), 3, 'X') @ Matrix.Rotation(rad(12), 3, 'Z')).to_euler(); e.location = (-.05, -.12, 1.0); rest(e)
    return (.0, -.05, .86), 8.0, 0, 20
def coil(): # a pencil coil: the black cap on +z, the stem along -z, the plug on +y
    b = now(); red = mat('coilred', (.62, .006, .012), 0, .3, .03, 300); red.node_tree.nodes['Principled BSDF'].inputs['Coat Weight'].default_value = .35
    resin = mat('resin', (.012, .012, .014), 0, .16); rub = mat('stem', (.013, .013, .015), 0, .5, .05, 200)
    shape = lambda g: rounded([(-.33 + g, -.55 + g), (.33 - g, -.55 + g), (.33 - g, .28 - g * .4), (.25 - g, .42 - g), (-.25 + g, .42 - g), (-.33 + g, .28 - g * .4)], [.1, .1, .08, .08, .08, .08])
    extrude(shape(0), .46, red, .022); extrude(shape(.045), .03, resin, .012, (0, 0, .445)); extrude(shape(.02), .06, red, .015, (0, 0, -.05))
    # the ear with its steel sleeve
    ear = extrude(rounded([(.2, .02), (.44, .06), (.58, .2), (.58, .36), (.44, .46), (.2, .40)], .1), .36, red, .02, (0, 0, .09)); ring((.43, .26, .08), (.43, .26, .465), .105, .072, STEEL, .006); cyl((.43, .26, .1), (.43, .26, .44), .073, BORE(), bev=0)
    # the plug, tilted up
    p = now(); box((0, .16, 0), (.46, .4, .24), red, bev=.03); w = .56; h = .3; sh = extrude(rounded([(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)], .11), .36, red, .012, (0, .3, 0), (0, 1, 0)); cut(sh, extrude(rounded([(-w / 2 + .045, -h / 2 + .045), (w / 2 - .045, -h / 2 + .045), (w / 2 - .045, h / 2 - .045), (-w / 2 + .045, h / 2 - .045)], .08), .4, BLACK, 0, (0, .38, 0), (0, 1, 0)))
    for i in range(4): box((-.135 + i * .09, .47, 0), (.035, .2, .018), GOLD, bev=.003)
    box((0, .5, .165), (.16, .12, .04), red, bev=.01); group(p, (0, .34, .27), (rad(34), 0, 0))
    for i in range(3): box((-.15 + i * .15, -.557, .14), (.1, .03, .16), red, bev=.01)
    # the stem: a ribbed seal, the tube, the boot of the plug
    lathe([(0, -.02), (.25, -.02)] + [q for i in range(4) for q in ((.25, -.06 - i * .07), (.20, -.075 - i * .07), (.20, -.10 - i * .07), (.25 - i * .008, -.115 - i * .07))] + [(.19, -.36), (.175, -.42), (.20, -.46), (.20, -.56), (.15, -.60), (.13, -.66), (.13, -1.25), (.165, -1.32), (.175, -1.38), (.155, -2.02), (.145, -2.05), (.095, -2.05), (.085, -1.8), (0, -1.8)], rub, bev=.006, n=64)
    helix(.07, .2, 4, .008, STEEL, (0, 0, -2.02)); return b
def ignitioncoils():
    BENCH.append(1)
    Y = rad(27)
    for i, roll in enumerate((3, -4, 2, -2)):
        k = (i - 1.5) * 1.16; e = group(coil(), (.42 + k * cos(Y), -.72 + k * sin(Y), .58)); R = Matrix.Rotation(Y + rad(roll), 3, 'Z') @ Matrix.Rotation(rad(90 - 9), 3, 'X') @ Matrix.Rotation(rad(roll), 3, 'Z'); e.rotation_euler = R.to_euler(); rest(e)
    return (.0, .0, .36), 11.0, 0, 36
def manualswap(): # what turns an automatic into a manual: three pedals on their bracket, the lever with its boot, a clutch disc
    BENCH.append(1); rub = mat('pad', (.014, .014, .016), 0, .55, .04, 160); lea = mat('leather', (.022, .02, .02), 0, .5, .12, 90); white = mat('paint', (.85, .85, .83), 0, .4)
    b = now()
    extrude(rounded([(-.95, -.55), (.95, -.55), (.95, .55), (-.95, .55)], .12), .09, CAST, .02, (0, .5, 1.5), (0, 1, 0)) # the plate to the bulkhead
    for x in (-.82, .82):
        for z in (1.1, 1.9): bolt((x, .5, z), (0, -1, 0), .06, STEEL)
    cyl((-.98, .12, 1.72), (.98, .12, 1.72), .06, STEEL)
    for x in (-.9, -.3, .3, .9): box((x, .28, 1.68), (.06, .46, .34), CAST, bev=.02)
    for x, w, h, low in ((-.6, .42, .36, .0), (0, .42, .36, .0), (.6, .26, .78, .1)):
        ring((x - .1, .12, 1.72), (x + .1, .12, 1.72), .12, .06, DARK)
        pipe([(x, .12, 1.72), (x, .0, 1.3), (x, -.2, .85), (x, -.5, .52 + low)], .055, STEEL); q = now(); box((0, 0, 0), (w, .05, h), ALU, bev=.02); box((0, -.04, 0), (w * .92, .05, h * .94), rub, bev=.02)
        for i in range(int(h / .075)): box((0, -.072, -h / 2 + .06 + i * .075), (w * .8, .025, .03), rub, bev=.008)
        group(q, (x, -.54, .5 + low), (rad(-28), 0, 0))
    helix(.1, .5, 7, .022, STEEL, (-.6, .2, 1.05)); group(b, (-1.15, .35, -.2), (0, 0, rad(-14)))
    b = now(); extrude(rounded([(-.62, -.62), (.62, -.62), (.62, .62), (-.62, .62)], .14), .1, CAST, .025)
    for x in (-.5, .5):
        for y in (-.5, .5): bolt((x, y, .1), (0, 0, 1), .06, STEEL)
    ring((0, 0, .1), (0, 0, .17), .46, .38, ALU, .012); lathe([(0, .12), (.40, .12), (.41, .2), (.30, .27), (.33, .34), (.24, .42), (.26, .49), (.17, .58), (.18, .64), (.10, .76), (.07, .8), (0, .8)], lea, bev=.02, n=48)
    cyl((0, 0, .7), (0, 0, 1.5), .05, STEEL); ring((0, 0, 1.36), (0, 0, 1.5), .1, .04, ALU, .01)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=.27, location=(0, 0, 1.68), segments=64, ring_count=32); done(bpy.context.object, BLACK)
    k = now(); cyl((0, 0, 0), (0, 0, .03), .17, ALU, n=96) # the gates on the knob
    for x in (-.08, 0, .08): box((x, 0, .032), (.016, .16, .008), BLACK, bev=0)
    box((0, 0, .032), (.17, .016, .008), BLACK, bev=0); group(k, (0, -.135, 1.895), (rad(32), 0, 0)); group(b, (1.15, -.35, 0), (0, 0, rad(10)))
    b = now(); ring((0, 0, 0), (0, 0, .09), .82, .5, mat('lining', (.16, .115, .07), .1, .75, .2, 120), .012, 128); cyl((0, 0, .02), (0, 0, .07), .52, STEEL, n=96); ring((0, 0, -.05), (0, 0, .2), .17, .1, ALU, .01)
    for i in range(6): t = i * pi / 3; q = now(); helix(.075, .24, 5, .02, mat('spring', (.5, .05, .03), .3, .35)); group(q, (.33 * cos(t) + .12 * sin(t), .33 * sin(t) - .12 * cos(t), .08), (rad(90), 0, t))
    for i in range(24): t = i * pi / 12; cyl((.66 * cos(t), .66 * sin(t), .088), (.66 * cos(t), .66 * sin(t), .096), .028, GOLD, bev=0)
    for i in range(12): t = i * pi / 6 + .13; box((.66 * cos(t), .66 * sin(t), .09), (.34, .025, .012), BLACK, r=(0, 0, t), bev=0)
    group(b, (.05, -1.35, .06), (rad(6), 0, 0))
    return (.0, -.2, .78), 10.4, 8, 24
ALL = dict(manualswap=manualswap, conefilter=conefilter, throttlebody=throttlebody, timingkit=timingkit, timingchain=timingchain, waterpump=waterpump, coilpacks=ignitioncoils, ecu=ecu, pistons=pistons, gears=gears, sequential=sequential, stripped=stripped, cage=cage, carbon=carbonkit, diff=diff, silencer=silencer, headers=headers, exhaust=exhaust, manifold=manifold, itb=itb, cams=cams, head=head, driveshaft=driveshaft, springs=springs, coilovers=coilovers)
for name in NAMES or ALL:
    bpy.ops.wm.read_factory_settings(use_empty=True); mats(); BENCH.clear(); t, d, az, el = ALL[name](); studio(t, d, az, el)
    bpy.context.scene.render.filepath = f'{OUT}/{name}.png'; bpy.ops.render.render(write_still=True); print('OK', name, flush=True)
