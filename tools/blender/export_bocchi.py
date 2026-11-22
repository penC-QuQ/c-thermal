# 从 波奇.blend 的「普通」集合导出软渲染器网格头文件，需在 Blender 内运行。
# 源 .blend 位于 tools/assets/，也可用 --blend 覆盖；示例：
#   blender --factory-startup -noaudio --background --python tools/blender/export_bocchi.py -- \
#     --out "src/UI/settings_page/bocchi_model.h"

import argparse
import math
import re
import sys
from pathlib import Path

import bpy

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BLEND = REPO_ROOT / "tools" / "assets" / "波奇.blend"
DEFAULT_OUT = REPO_ROOT / "src" / "UI" / "settings_page" / "bocchi_model.h"
COLLECTION_NAME = "普通"
FACE_ANCHOR_NAMES = ("眼睛.002", "眼泪.002")
POS_SCALE = 32767
NORMAL_SCALE = 127
FALLBACK_COLOR = 0xFF00FF

DECIMATE_RATIOS = {
    "主体.002": 0.25,
    "眼泪.002": 0.30,
    "蓝立方.002": 0.22,
    "黄立方.002": 0.22,
    "呆毛.002": 0.45,
    "眼睛.002": 0.85,
}

SUBSURF_LEVELS = {
    "眼睛.002": 1,
    "呆毛.002": 0,
}

PALETTE = {
    "粉": 0xF0B6CF,
    "粉毛": 0xF0B6CF,
    "蓝": 0x9ACBF5,
    "蓝毛": 0x9ACBF5,
    "黄": 0xF2DE8A,
    "黄毛": 0xF2DE8A,
    "眼睛": 0x333333,
    "眼泪": 0xD8F4FF,
}

SHADER_COLOR_INPUTS = {
    "BSDF_PRINCIPLED": "Base Color",
    "BSDF_DIFFUSE": "Color",
    "BSDF_HAIR_PRINCIPLED": "Color",
    "BSDF_GLASS": "Color",
    "EMISSION": "Color",
}


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(description="导出 About 页 3D 团子网格")
    parser.add_argument("--blend", default=str(DEFAULT_BLEND), help="源 .blend 路径（默认 tools/assets/波奇.blend）")
    parser.add_argument("--out", default=str(DEFAULT_OUT), help="输出头文件路径")
    return parser.parse_args(argv)


def linear_to_srgb(value):
    value = min(max(value, 0.0), 1.0)
    if value <= 0.0031308:
        return value * 12.92
    return 1.055 * (value ** (1.0 / 2.4)) - 0.055


def rgb888_to_565(rgb):
    r, g, b = rgb
    return ((r * 31 + 127) // 255) << 11 | ((g * 63 + 127) // 255) << 5 | ((b * 31 + 127) // 255)


def shader_linear_color(material):
    if material is None or material.node_tree is None:
        return None
    for node in material.node_tree.nodes:
        socket_name = SHADER_COLOR_INPUTS.get(node.type)
        if socket_name is None:
            continue
        socket = node.inputs.get(socket_name)
        if socket is None or socket.is_linked:
            continue
        value = socket.default_value
        if hasattr(value, "__len__") and len(value) >= 3:
            return tuple(value[:3])
    return None


def material_color(material, color_cache, report):
    name = material.name if material is not None else ""
    cached = color_cache.get(name)
    if cached is not None:
        return cached

    rgb = PALETTE.get(name)
    if rgb is None:
        rgb = PALETTE.get(re.sub(r"\.\d+$", "", name))
    if rgb is not None:
        source = "调色板"
    else:
        linear = shader_linear_color(material)
        if linear is None:
            rgb = FALLBACK_COLOR
            source = "未识别"
            print("警告: 材质「%s」无法取色，使用 #FF00FF" % name, flush=True)
        else:
            rgb = 0
            for channel in linear:
                value = int(round(linear_to_srgb(channel) * 255))
                rgb = (rgb << 8) | min(max(value, 0), 255)
            source = "节点取色"

    color = rgb888_to_565(((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF))
    report[name] = (source, "#%06X" % rgb, color)
    color_cache[name] = color
    return color


def ensure_collection_visible(collection):
    def walk(layer_collection):
        if layer_collection.collection == collection:
            layer_collection.exclude = False
            layer_collection.hide_viewport = False
            layer_collection.collection.hide_viewport = False
            return True
        for child in layer_collection.children:
            if walk(child):
                layer_collection.exclude = False
                return True
        return False

    if bpy.context.view_layer.layer_collection is not None:
        walk(bpy.context.view_layer.layer_collection)
        bpy.context.view_layer.update()


def prepare_export_modifiers(collection):
    records = []
    for obj in collection.objects:
        if obj.type != 'MESH':
            continue

        level = SUBSURF_LEVELS.get(obj.name)
        if level is not None:
            for modifier in obj.modifiers:
                if modifier.type == 'SUBSURF':
                    modifier.levels = level
                    modifier.render_levels = level

        ratio = DECIMATE_RATIOS.get(obj.name)
        if ratio is not None and ratio < 1.0:
            modifier = obj.modifiers.new(name="__export_decimate", type='DECIMATE')
            modifier.decimate_type = 'COLLAPSE'
            modifier.ratio = ratio
            modifier.use_collapse_triangulate = True
            records.append((obj, modifier))

    bpy.context.view_layer.update()
    return records


def cleanup_export_modifiers(records):
    for obj, modifier in records:
        obj.modifiers.remove(modifier)
    bpy.context.view_layer.update()


def collect_triangles(collection, depsgraph, color_cache, report, stats):
    triangles = []
    for obj in sorted(collection.objects, key=lambda item: item.name):
        if obj.type != 'MESH':
            print("跳过非网格对象「%s」（%s）" % (obj.name, obj.type), flush=True)
            continue

        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        try:
            mesh.calc_loop_triangles()
            matrix = evaluated.matrix_world
            normal_matrix = matrix.to_3x3().inverted_safe().transposed()
            flip_winding = matrix.determinant() < 0.0
            corners = mesh.corner_normals

            slot_colors = [
                material_color(slot.material, color_cache, report)
                for slot in obj.material_slots
            ]
            if not slot_colors:
                slot_colors = [
                    material_color(material, color_cache, report)
                    for material in mesh.materials
                ]

            for triangle in mesh.loop_triangles:
                color = slot_colors[triangle.material_index] if triangle.material_index < len(slot_colors) else FALLBACK_COLOR
                face_normal = normal_matrix @ triangle.normal
                face_normal.normalize()
                samples = []
                for loop_index in triangle.loops:
                    position = matrix @ mesh.vertices[mesh.loops[loop_index].vertex_index].co
                    normal = (normal_matrix @ corners[loop_index].vector).normalized()
                    if normal.length_squared < 0.5:
                        normal = face_normal
                    samples.append(((position.x, position.y, position.z), (normal.x, normal.y, normal.z), color))
                if flip_winding:
                    samples.reverse()
                triangles.extend(samples)
            stats[obj.name] = (len(mesh.vertices), len(mesh.loop_triangles))
        finally:
            evaluated.to_mesh_clear()
    return triangles


def mesh_vertex_centroid(collection, depsgraph, name):
    obj = collection.objects.get(name)
    if obj is None or obj.type != 'MESH':
        return None
    evaluated = obj.evaluated_get(depsgraph)
    mesh = evaluated.to_mesh()
    try:
        if not mesh.vertices:
            return None
        matrix = evaluated.matrix_world
        total = [0.0, 0.0, 0.0]
        for vertex in mesh.vertices:
            position = matrix @ vertex.co
            total[0] += position.x
            total[1] += position.y
            total[2] += position.z
        return tuple(value / len(mesh.vertices) for value in total)
    finally:
        evaluated.to_mesh_clear()


def compute_face_angle(collection, depsgraph, triangles):
    xs = [sample[0][0] for sample in triangles]
    ys = [sample[0][1] for sample in triangles]
    center_x = (min(xs) + max(xs)) * 0.5
    center_y = (min(ys) + max(ys)) * 0.5
    extent_xy = max(max(xs) - min(xs), max(ys) - min(ys))

    angles = {}
    for name in FACE_ANCHOR_NAMES:
        centroid = mesh_vertex_centroid(collection, depsgraph, name)
        if centroid is None:
            continue
        offset_x = centroid[0] - center_x
        offset_y = centroid[1] - center_y
        angle = math.atan2(offset_x, -offset_y)
        angles[name] = (angle, offset_x, offset_y)
        print("自动朝向: %s 质心偏移 XY (%+.4f, %+.4f)，相对 -Y 夹角 %+.2f°" % (
            name, offset_x, offset_y, math.degrees(angle)), flush=True)

    if not angles:
        print("错误: 找不到可用的朝向锚点（%s）" % ", ".join(FACE_ANCHOR_NAMES), flush=True)
        sys.exit(1)

    angle, offset_x, offset_y = angles["眼睛.002"] if "眼睛.002" in angles else next(iter(angles.values()))
    if math.hypot(offset_x, offset_y) < extent_xy * 0.02:
        print("警告: 锚点质心距集合中心过近，朝向可能不可靠", flush=True)
    for name, (other, _, _) in angles.items():
        if abs(math.degrees(other - angle)) > 15.0:
            print("警告: %s 的朝向角与主锚点相差 %.2f°" % (name, math.degrees(other - angle)), flush=True)
    return angle


def rotate_triangles(triangles, angle):
    cos_a = math.cos(-angle)
    sin_a = math.sin(-angle)
    rotated = []
    for position, normal, color in triangles:
        x, y, z = position
        nx, ny, nz = normal
        rotated.append((
            (x * cos_a - y * sin_a, x * sin_a + y * cos_a, z),
            (nx * cos_a - ny * sin_a, nx * sin_a + ny * cos_a, nz),
            color,
        ))
    return rotated


def quantize(triangles):
    xs = [sample[0][0] for sample in triangles]
    ys = [sample[0][1] for sample in triangles]
    zs = [sample[0][2] for sample in triangles]
    center = ((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, (min(zs) + max(zs)) * 0.5)
    extent = max(max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
    if extent <= 0.0:
        raise RuntimeError("集合包围盒尺寸为 0，无法缩放")
    scale = 1.0 / extent

    vertices = []
    indices = []
    unique = {}
    for position, normal, color in triangles:
        quantized_position = tuple(
            min(max(int(round((position[axis] - center[axis]) * scale * POS_SCALE)), -POS_SCALE), POS_SCALE)
            for axis in range(3)
        )
        quantized_normal = tuple(
            min(max(int(round(normal[axis] * NORMAL_SCALE)), -NORMAL_SCALE), NORMAL_SCALE)
            for axis in range(3)
        )
        key = quantized_position + quantized_normal + (color,)
        index = unique.get(key)
        if index is None:
            index = len(vertices)
            unique[key] = index
            vertices.append(key)
        indices.append(index)

    return vertices, indices, center, extent


def format_vert(key):
    return "    {%d, %d, %d, %d, %d, %d, 0x%04X}," % key


def build_header(blend_path, out_path, collection, stats, vertices, indices, center, extent, angle):
    tri_count = len(indices) // 3
    try:
        shown_blend = blend_path.relative_to(REPO_ROOT)
    except ValueError:
        shown_blend = Path(blend_path.name)
    try:
        shown_out = out_path.relative_to(REPO_ROOT)
    except ValueError:
        shown_out = out_path

    object_names = " ".join(sorted(stats))
    lines = []
    lines.append("// 本文件由 tools/blender/export_bocchi.py 自动生成，请勿手工修改。")
    lines.append('// 生成命令: blender --factory-startup -noaudio --background --python tools/blender/export_bocchi.py -- --blend "%s" --out "%s"' % (shown_blend, shown_out))
    lines.append("// 来源: %s 集合「%s」: %s" % (blend_path.name, collection.name, object_names))
    lines.append("// 顶点 %d，三角面 %d，索引 %d" % (len(vertices), tri_count, len(indices)))
    lines.append("// 坐标已按包围盒居中并缩放至最大边长 1.0；位置 int16/%d，法线 int8/%d，颜色 RGB565" % (POS_SCALE, NORMAL_SCALE))
    lines.append("// 自动朝向: 按眼睛质心绕 Z 轴旋转 %+.2f°，使正面在 yaw=0 时朝向 -Y" % -math.degrees(angle))
    decimate_text = ", ".join("%s x%.2f" % (name, ratio) for name, ratio in DECIMATE_RATIOS.items())
    subsurf_text = ", ".join("%s L%d" % (name, level) for name, level in SUBSURF_LEVELS.items())
    lines.append("// 减面: %s; 细分: %s" % (decimate_text, subsurf_text))
    lines.append("// 坐标轴: 保持 Blender 右手系（Z 向上），未做镜像")
    lines.append("// 居中前 bbox 中心 (%.4f, %.4f, %.4f)，原尺寸 %.4f" % (center[0], center[1], center[2], extent))
    lines.append("")
    lines.append("#ifndef __BOCCHI_MODEL_H_")
    lines.append("#define __BOCCHI_MODEL_H_")
    lines.append("")
    lines.append('#include "soft_renderer.h"')
    lines.append("")
    lines.append("static const soft_vert_t bocchi_verts[] = {")
    for index in range(0, len(vertices), 4):
        lines.append(" ".join(format_vert(item) for item in vertices[index:index + 4]))
    lines.append("};")
    lines.append("")
    lines.append("static const uint16_t bocchi_indices[] = {")
    for index in range(0, len(indices), 12):
        chunk = indices[index:index + 12]
        lines.append("    " + " ".join("%d," % value for value in chunk))
    lines.append("};")
    lines.append("")
    lines.append("static const soft_mesh_t bocchi_mesh = {")
    lines.append("    bocchi_verts, (uint16_t)(sizeof(bocchi_verts) / sizeof(bocchi_verts[0])),")
    lines.append("    bocchi_indices, (uint16_t)(sizeof(bocchi_indices) / sizeof(bocchi_indices[0]) / 3)")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    return "\n".join(lines)


def main():
    args = parse_args()
    blend_path = Path(args.blend)
    out_path = Path(args.out)
    if not blend_path.is_file():
        print("错误: 找不到 .blend 文件 %s" % blend_path, flush=True)
        sys.exit(1)

    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    collection = bpy.data.collections.get(COLLECTION_NAME)
    if collection is None:
        print("错误: .blend 中没有集合「%s」，现有集合: %s" % (COLLECTION_NAME, ", ".join(item.name for item in bpy.data.collections)), flush=True)
        sys.exit(1)
    ensure_collection_visible(collection)

    modifiers = prepare_export_modifiers(collection)
    depsgraph = bpy.context.evaluated_depsgraph_get()
    color_cache = {}
    report = {}
    stats = {}
    try:
        triangles = collect_triangles(collection, depsgraph, color_cache, report, stats)
        if not triangles:
            print("错误: 集合「%s」没有可导出的三角面" % COLLECTION_NAME, flush=True)
            sys.exit(1)
        angle = compute_face_angle(collection, depsgraph, triangles)
    finally:
        cleanup_export_modifiers(modifiers)

    triangles = rotate_triangles(triangles, angle)
    print("自动朝向: 绕 Z 轴旋转 %+.2f°，正面已对齐 -Y" % -math.degrees(angle), flush=True)

    vertices, indices, center, extent = quantize(triangles)
    if len(vertices) > 65535:
        print("错误: 去重后顶点数 %d 超过 uint16 索引上限" % len(vertices), flush=True)
        sys.exit(1)
    if max(indices) >= len(vertices):
        print("错误: 索引越界", flush=True)
        sys.exit(1)
    if any(item[6] > 0xFFFF for item in vertices):
        print("错误: 颜色超出 RGB565 范围", flush=True)
        sys.exit(1)

    text = build_header(blend_path, out_path, collection, stats, vertices, indices, center, extent, angle)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(text, encoding="utf-8", newline="\n")
    header_bytes = len(text.encode("utf-8"))

    print("", flush=True)
    print("=== 导出完成 ===", flush=True)
    for name in sorted(stats):
        print("  %-12s 顶点 %5d  三角面 %5d" % (name, stats[name][0], stats[name][1]), flush=True)
    print("材质映射:", flush=True)
    for name in sorted(report):
        source, hex_color, packed = report[name]
        print("  %-10s %s -> 0x%04X  %s" % (name, hex_color, packed, source), flush=True)
    print("减面配置: %s; 细分: %s" % (DECIMATE_RATIOS, SUBSURF_LEVELS), flush=True)
    print("顶点 %d（去重后），三角面 %d，索引 %d" % (len(vertices), len(indices) // 3, len(indices)), flush=True)
    print("文件: %s（%d 字节）" % (out_path, header_bytes), flush=True)
    print("data 区估算: verts %d B + indices %d B = %d B" % (len(vertices) * 12, len(indices) * 2, len(vertices) * 12 + len(indices) * 2), flush=True)


if __name__ == "__main__":
    main()
