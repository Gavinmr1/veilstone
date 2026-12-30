"""Run with Unreal's Python console in fresh, single-player Forgotten Sanctuary PIE.

The test moves the pawn and spawns temporary PIE actors. Stop PIE after the result.
"""
import unreal as ue


def run_portal_checks():
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_game_world()
    if not world or "Lvl_ForgottenSanctuary" not in world.get_path_name():
        raise RuntimeError("Start PIE on Lvl_ForgottenSanctuary first")
    pawn = ue.GameplayStatics.get_player_character(world, 0)
    controller = pawn.get_controller()
    caster = pawn.get_portal_caster_component()
    result = ue.VeilstoneApertureResult
    # Camera poses are measured against the production level. Lengths are in cm.
    cases = [
        ("boulder", (998, 52130, 4476.58), 0, -89.8, result.ADJUSTED, 600),
        ("gateway", (22815, 61080, 4643.02), 0, -89.8, result.CLEAR, 444),
        ("floor", (6400, 58200, 5502.15), 0, -89.8, result.CLEAR, 600),
        ("steep bank", (8955, 61000, 4890), 0, -89.8, result.BLOCKED, None),
        ("timber wall", (22300, 60550, 5161), 0, 0, result.CLEAR, 600),
    ]

    def checks():
        for label, position, yaw, pitch, expected, length in cases:
            pawn.character_movement.stop_movement_immediately()
            pawn.character_movement.set_movement_mode(ue.MovementMode.MOVE_FLYING)
            pawn.set_actor_location(ue.Vector(*position), False, True)
            controller.set_control_rotation(ue.Rotator(roll=0, pitch=pitch, yaw=yaw))
            yield 0.5
            target = caster.find_portal_target()
            assert target and target.aperture_result == expected, (label, target)
            if label == "boulder":
                assert abs(target.location.z - 4400.3) < 2, target.location
            if label == "floor":
                assert abs(target.location.z - 5406) < 0.1, target.location
            preview = caster.spawn_portal_preview(target, ue.VeilstoneElement.ICE)
            if length is None:
                assert not preview, label
                continue
            assert preview, label
            ice = preview.spawn_ice_block()
            assert ice, label
            yield 1.4
            mesh = ice.get_component_by_class(ue.StaticMeshComponent)
            actual = mesh.get_world_scale().x * mesh.static_mesh.get_bounds().box_extent.x * 2
            assert abs(actual - length) < 2, (label, actual, length)

    steps = checks()
    remaining = 0

    def advance(delta):
        nonlocal remaining
        remaining -= delta
        if remaining > 0:
            return
        try:
            remaining = next(steps)
            return
        except StopIteration:
            ue.log("Portal aperture PIE checks passed")
        except Exception:
            ue.unregister_slate_post_tick_callback(handle)
            raise
        ue.unregister_slate_post_tick_callback(handle)

    handle = ue.register_slate_post_tick_callback(advance)


run_portal_checks()
