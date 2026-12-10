"""Pack the enclosure STLs into 3MF files for Bambu Studio (256 x 256 plate).

  booster-pod-all-parts.3mf  one plate: shell + green accent inlay (one object,
                             two parts), cap, retainer, 2 buttons, stand, 6 screws
  booster-pod-fittest.3mf    the 15-minute fit check, with its inlay
  booster-pod-v0.4-reprint.3mf  only the parts that changed in v0.4 (shell +
                             inlay, cap, retainer, 2 plungers, 6 screws): the stand
                             from earlier prints still fits

Usage: python make_3mf.py   (needs trimesh; run from this folder)
"""
import zipfile
import trimesh

STL = 'stl/booster-pod-%s.stl'


def load(name):
    m = trimesh.load(STL % name)
    return m


def mesh_xml(m, oid, name):
    v = '\n'.join('<vertex x="%.7g" y="%.7g" z="%.7g"/>' % tuple(p) for p in m.vertices)
    t = '\n'.join('<triangle v1="%d" v2="%d" v3="%d"/>' % tuple(f) for f in m.faces)
    return ('<object id="%d" name="%s" type="model"><mesh><vertices>\n%s\n</vertices>'
            '<triangles>\n%s\n</triangles></mesh></object>' % (oid, name, v, t))


def write_3mf(path, objects):
    """objects: list of (name, [(part_name, mesh)], (x, y)). Parts keep their
    relative positions; the group is centred on (x, y) with its bottom at z=0."""
    res, build, oid = [], [], 1
    for name, parts, (x, y) in objects:
        allv = trimesh.util.concatenate([m for _, m in parts])
        cx, cy = (allv.bounds[0][:2] + allv.bounds[1][:2]) / 2
        z0 = allv.bounds[0][2]
        comp_ids = []
        for pname, m in parts:
            mm = m.copy()
            mm.apply_translation([-cx, -cy, -z0])
            res.append(mesh_xml(mm, oid, pname))
            comp_ids.append(oid)
            oid += 1
        if len(comp_ids) == 1:
            top = comp_ids[0]
        else:
            comps = ''.join('<component objectid="%d"/>' % c for c in comp_ids)
            res.append('<object id="%d" name="%s" type="model"><components>%s</components></object>'
                       % (oid, name, comps))
            top = oid
            oid += 1
        build.append('<item objectid="%d" transform="1 0 0 0 1 0 0 0 1 %.2f %.2f 0"/>' % (top, x, y))
    model = ('<?xml version="1.0" encoding="UTF-8"?>\n'
             '<model unit="millimeter" xml:lang="en-US" '
             'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
             '<metadata name="Title">Booster display pod</metadata>'
             '<resources>%s</resources><build>%s</build></model>') % (''.join(res), ''.join(build))
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml',
                   '<?xml version="1.0" encoding="UTF-8"?>'
                   '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                   '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                   '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>'
                   '</Types>')
        z.writestr('_rels/.rels',
                   '<?xml version="1.0" encoding="UTF-8"?>'
                   '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Target="/3D/3dmodel.model" Id="rel0" '
                   'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
        z.writestr('3D/3dmodel.model', model)


inlay = load('accent_inlay')
write_3mf('booster-pod-all-parts.3mf', [
    ('Pod shell (white) + accents (GREEN)', [('shell - white', load('shell')),
                                             ('accent inlay - GREEN', inlay)], (60, 70)),
    ('Rear cap (white)', [('cap', load('cap'))], (140, 70)),
    ('Retainer ring (white)', [('retainer', load('retainer'))], (212, 70)),
    ('BOOT button (white)', [('button', load('button'))], (125, 140)),
    ('BOOT button spare (white)', [('button', load('button'))], (140, 140)),
    ('Stand (GREEN)', [('stand', load('stand'))], (60, 175)),
] + [('Cap screw %d (white)' % (i + 1), [('screw', load('screw'))], (150 + 12 * i, 205)) for i in range(6)])
write_3mf('booster-pod-fittest.3mf', [
    ('Fit test (white) + accents (GREEN)', [('fit test - white', load('fittest')),
                                            ('accent inlay - GREEN', inlay)], (128, 128)),
])
write_3mf('booster-pod-v0.4-reprint.3mf', [
    ('Pod shell (white) + accents (GREEN)', [('shell - white', load('shell')),
                                             ('accent inlay - GREEN', inlay)], (60, 70)),
    ('Rear cap (white)', [('cap', load('cap'))], (140, 70)),
    ('Retainer ring (white)', [('retainer', load('retainer'))], (100, 170)),
    ('BOOT button (white)', [('button', load('button'))], (170, 150)),
    ('BOOT button spare (white)', [('button', load('button'))], (185, 150)),
] + [('Cap screw %d (white)' % (i + 1), [('screw', load('screw'))], (150 + 12 * i, 205)) for i in range(6)])
print('written')
