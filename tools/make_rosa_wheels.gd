# Bakes the "Truck Wheels" model (models/truck_wheels, CC-BY HGowl) into two wheel meshes:
# the single front wheel and the rear dual pair, each centred on its axle with the axle along
# X and the outer face (hub, wheel nuts) toward +X, ready to hang under a VehicleWheel3D.
#   godot --headless --path game --script res://../tools/make_rosa_wheels.gd   (from the repo root)
extends SceneTree

func _init():
	var scene = load("res://models/truck_wheels/scene.gltf").instantiate()
	var meshes := []
	for node in scene.find_children("*", "MeshInstance3D", true, false):
		meshes.append(node.mesh)
	# In the model's own space the axle is X; the front wheel sits at -Y, the duals at +Y.
	for side in [{"name": "front", "sign": -1.0}, {"name": "rear", "sign": 1.0}]:
		# Centre: the middle of this wheel's tread (all tyres together for the duals).
		var lo := Vector3(INF, INF, INF)
		var hi := -lo
		for mesh in meshes:
			if mesh.surface_get_material(0).resource_name != "Tyre_tread":
				continue
			for p in mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]:
				if signf(p.y) == side.sign:
					lo = lo.min(p)
					hi = hi.max(p)
		var centre := (lo + hi) * 0.5
		# Both come with their outer face (hub and wheel nuts) toward +X: left wheels use them as
		# they are, right wheels turn them half round.
		var flip := false
		var out := ArrayMesh.new()
		for mesh in meshes:
			var arrays: Array = mesh.surface_get_arrays(0)
			var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
			var normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
			var tangents: PackedFloat32Array = arrays[Mesh.ARRAY_TANGENT] if arrays[Mesh.ARRAY_TANGENT] != null else PackedFloat32Array()
			var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
			var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
			var remap := {}
			var nv := PackedVector3Array()
			var nn := PackedVector3Array()
			var nt := PackedFloat32Array()
			var nu := PackedVector2Array()
			var ni := PackedInt32Array()
			for t in range(0, indices.size(), 3):
				var c: Vector3 = (verts[indices[t]] + verts[indices[t + 1]] + verts[indices[t + 2]]) / 3.0
				if signf(c.y) != side.sign:
					continue
				for k in 3:
					var i: int = indices[t + k]
					if not remap.has(i):
						remap[i] = nv.size()
						var p: Vector3 = verts[i] - centre
						var n: Vector3 = normals[i]
						# Model (axle X, Y and Z radial) -> wheel: axle X, up Y, forward Z.
						if flip:  # turn half round the vertical: outer face to +X
							p = Vector3(-p.x, p.y, -p.z)
							n = Vector3(-n.x, n.y, -n.z)
						nv.append(Vector3(p.x, p.z, p.y))
						nn.append(Vector3(n.x, n.z, n.y))
						if tangents.size() > 0:
							var tx: float = tangents[i * 4]
							var ty: float = tangents[i * 4 + 1]
							var tz: float = tangents[i * 4 + 2]
							if flip:
								tx = -tx
								tz = -tz
							nt.append_array([tx, tz, ty, -tangents[i * 4 + 3]])
						if uvs.size() > 0:
							nu.append(uvs[i])
					ni.append(remap[i])
			if ni.is_empty():
				continue
			# Swapping Y and Z mirrors the mesh: reverse each triangle so faces stay outward.
			for t in range(0, ni.size(), 3):
				var a := ni[t + 1]
				ni[t + 1] = ni[t + 2]
				ni[t + 2] = a
			var surface := []
			surface.resize(Mesh.ARRAY_MAX)
			surface[Mesh.ARRAY_VERTEX] = nv
			surface[Mesh.ARRAY_NORMAL] = nn
			if nt.size() > 0:
				surface[Mesh.ARRAY_TANGENT] = nt
			if nu.size() > 0:
				surface[Mesh.ARRAY_TEX_UV] = nu
			surface[Mesh.ARRAY_INDEX] = ni
			out.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, surface)
			out.surface_set_material(out.get_surface_count() - 1, mesh.surface_get_material(0))
		var path := "res://models/truck_wheels/rosa_%s_wheel.res" % side.name
		ResourceSaver.save(out, path)
		print("%s: centre %s, size %s -> %s (%d surfaces)" % [side.name, centre, hi - lo, path, out.get_surface_count()])
	scene.free()
	quit()
