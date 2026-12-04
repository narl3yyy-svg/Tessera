add_executable(tsr_unit_tests
  unit/main.cpp
  unit/test_units.cpp
  unit/test_expression.cpp
  unit/test_command.cpp
  unit/test_zip.cpp)
target_include_directories(tsr_unit_tests PRIVATE .)
target_link_libraries(tsr_unit_tests PRIVATE tsr::core)
add_test(NAME unit COMMAND tsr_unit_tests)

if(TSR_WITH_OCCT)
  add_executable(tsr_integration_tests
    unit/main.cpp
    integration/test_document.cpp)
  target_include_directories(tsr_integration_tests PRIVATE .)
  target_link_libraries(tsr_integration_tests PRIVATE tsr::doc)
  add_test(NAME integration COMMAND tsr_integration_tests)

  add_executable(tsr_sketch_tests unit/main.cpp sketch/test_sketch.cpp)
  target_include_directories(tsr_sketch_tests PRIVATE .)
  target_link_libraries(tsr_sketch_tests PRIVATE tsr::sketch)
  add_test(NAME sketch COMMAND tsr_sketch_tests)
  set_tests_properties(integration PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()

if(TSR_WITH_PYTHON)
  # Same API path real Fusion scripts use; also round-trips a .tsr.
  add_test(NAME api_user_parameters
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_user_parameters.py
                               --save ${CMAKE_CURRENT_BINARY_DIR}/api_out.tsr
                               --open ${CMAKE_CURRENT_BINARY_DIR}/api_out.tsr
                               --script ${CMAKE_CURRENT_SOURCE_DIR}/api/check_reopened.py)
  add_test(NAME api_commands
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_commands.py)
  add_test(NAME api_sketch_extrude
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_extrude.py)
  add_test(NAME api_fillet_revolve
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_fillet_revolve.py)
  add_test(NAME api_modify
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_modify.py)
  add_test(NAME api_io_units
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_io_units.py)
  add_test(NAME api_timeline_groups
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_timeline_groups.py)
  add_test(NAME api_sketch_on_face
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_on_face.py)
  add_test(NAME api_fillet_sets
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_fillet_sets.py)
  add_test(NAME api_ground_components
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_ground_components.py)
  add_test(NAME api_configurations
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_configurations.py)
  add_test(NAME api_motion_link
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_motion_link.py)
  add_test(NAME api_canvas
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_canvas.py)
  add_test(NAME api_surface
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_surface.py)
  add_test(NAME api_revolve_edge
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_revolve_edge.py)
  add_test(NAME api_sweep_options
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sweep_options.py)
  add_test(NAME api_joint_origin
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_joint_origin.py)
  add_test(NAME api_rule_fillet
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_rule_fillet.py)
  add_test(NAME api_projection_follow
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_projection_follow.py)
  add_test(NAME api_drawing_kept
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_drawing_kept.py)
  add_test(NAME api_loft_centerline
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_loft_centerline.py)
  add_test(NAME api_contour_flange
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_contour_flange.py)
  add_test(NAME api_motion_study
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_motion_study.py)
  add_test(NAME api_contact_sets
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_contact_sets.py)
  add_test(NAME api_sheet_bend
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sheet_bend.py)
  add_test(NAME api_profile_identity
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_profile_identity.py)
  add_test(NAME api_history_script
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_history_script.py)
  add_test(NAME api_pattern_suppress
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_pattern_suppress.py)
  add_test(NAME api_text_style
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_text_style.py)
  add_test(NAME api_textures
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_textures.py)
  add_test(NAME api_conic_rho
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_conic_rho.py)
  add_test(NAME api_sheet_unfold
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sheet_unfold.py)
  add_test(NAME api_edge_axes
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_edge_axes.py)
  add_test(NAME api_adsk_sketch_extrude
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_adsk_sketch_extrude.py)
  add_test(NAME api_adsk_run
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_adsk_run.py)
  set_tests_properties(api_adsk_run PROPERTIES PASS_REGULAR_EXPRESSION "adsk run: OK")   # run() was called
  add_test(NAME example_fusion_style_plate
           COMMAND tessera-cli --script ${PROJECT_SOURCE_DIR}/examples/fusion_style_plate.py)
  set_tests_properties(example_fusion_style_plate PROPERTIES PASS_REGULAR_EXPRESSION "Plate made: 2[0-9]\\.[0-9] cm3")
  add_test(NAME api_surface_ruled
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_surface_ruled.py)
  add_test(NAME api_sheet_metal
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sheet_metal.py)
  add_test(NAME api_hole_pattern
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_hole_pattern.py)
  # Reference parts (tests/oracle): every case that passes today must keep passing.
  add_test(NAME oracle
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/oracle/run_oracle.py)
  set_tests_properties(oracle PROPERTIES TIMEOUT 900 ENVIRONMENT
                       "TSR_ORACLE_CASES=${CMAKE_CURRENT_SOURCE_DIR}/oracle/cases;TSR_ORACLE_REQUIRE_FILE=${CMAKE_CURRENT_SOURCE_DIR}/oracle/required.txt")
  add_test(NAME api_thin_extrude
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_thin_extrude.py)
  add_test(NAME api_rename
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_rename.py)
  add_test(NAME api_hole_tapped
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_hole_tapped.py)
  add_test(NAME api_sketch_patterns
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_patterns.py)
  add_test(NAME api_sketch_text
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_text.py)
  add_test(NAME api_ellipse
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_ellipse.py)
  add_test(NAME api_named_views
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_named_views.py)
  add_test(NAME api_project_to_surface
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_project_to_surface.py)
  add_test(NAME api_sketch_3d
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_3d.py)
  add_test(NAME api_curvature_constraint
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_curvature_constraint.py)
  add_test(NAME api_polygon_constraint
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_polygon_constraint.py)
  add_test(NAME api_chamfer_arcs
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_chamfer_arcs.py)
  add_test(NAME api_dimension_edit
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_dimension_edit.py)
  add_test(NAME api_control_closed
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_control_closed.py)
  add_test(NAME api_move_components
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_move_components.py)
  add_test(NAME api_pattern_components
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_pattern_components.py)
  add_test(NAME api_hole_edge_refs
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_hole_edge_refs.py)
  add_test(NAME api_thread_types
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_thread_types.py)
  add_test(NAME api_centerline
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_centerline.py)
  add_test(NAME api_loft_takeoff
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_loft_takeoff.py)
  add_test(NAME api_sketch_pattern_edit COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_pattern_edit.py)
  add_test(NAME api_combine_new_component COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_combine_new_component.py)
  add_test(NAME api_body_names_kept COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_body_names_kept.py)
  add_test(NAME api_component_replay COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_component_replay.py)
  add_test(NAME api_extrude_taper_holes COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_extrude_taper_holes.py)
  add_test(NAME api_joint_face_point COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_joint_face_point.py)
  add_test(NAME api_pattern_edge_direction COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_pattern_edge_direction.py)
  add_test(NAME api_export_archive
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_export_archive.py)
  add_test(NAME api_new_component_op
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_new_component_op.py)
  add_test(NAME api_curve_tags
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_curve_tags.py)
  add_test(NAME api_handle_constraints
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_handle_constraints.py)
  add_test(NAME api_sketch_3d_space
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_3d_space.py)
  add_test(NAME api_offset_options
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_offset_options.py)
  add_test(NAME api_spline_area
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_spline_area.py)
  add_test(NAME api_solver_large
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_solver_large.py)
  add_test(NAME api_point_on_spline
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_point_on_spline.py)
  add_test(NAME api_offset_curves
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_offset_curves.py)
  add_test(NAME api_fillet_curves
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_fillet_curves.py)
  add_test(NAME api_extend_curves
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_extend_curves.py)
  add_test(NAME api_text_box_path
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_text_box_path.py)
  add_test(NAME api_conic_control_spline
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_conic_control_spline.py)
  add_test(NAME api_feature_parameters
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_feature_parameters.py)
  add_test(NAME api_model_parameters
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_model_parameters.py)
  add_test(NAME api_timeline
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_timeline.py)
  add_test(NAME api_primitive_plane
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_primitive_plane.py)
  add_test(NAME api_plane_angle_edge
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_plane_angle_edge.py)
  add_test(NAME api_sweep_rail
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sweep_rail.py)
  add_test(NAME api_activate_component
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_activate_component.py)
  add_test(NAME api_lasting_names
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_lasting_names.py)
  add_test(NAME api_dependency_rebuild
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_dependency_rebuild.py)
  add_test(NAME api_versions
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_versions.py)
  add_test(NAME api_loft_rails
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_loft_rails.py)
  add_test(NAME api_sketch_3d_constraints
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_3d_constraints.py)
  add_test(NAME api_form
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_form.py)
  add_test(NAME api_timeline_scrub
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_timeline_scrub.py)
  add_test(NAME api_chamfer_types
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_chamfer_types.py)
  add_test(NAME api_feature_pattern
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_feature_pattern.py)
  add_test(NAME api_construct
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_construct.py)
  add_test(NAME api_sweep_loft_presspull
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sweep_loft_presspull.py)
  add_test(NAME api_parameters_expressions
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_parameters_expressions.py
                               --save ${CMAKE_CURRENT_BINARY_DIR}/api_params.tsr
                               --open ${CMAKE_CURRENT_BINARY_DIR}/api_params.tsr
                               --script ${CMAKE_CURRENT_SOURCE_DIR}/api/check_parameters_reopened.py)
  add_test(NAME api_extrude_faces
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_extrude_faces.py)
  add_test(NAME api_sketch_tools
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_tools.py)
  add_test(NAME api_construct_axes_points
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_construct_axes_points.py)
  add_test(NAME api_pipe_coil
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_pipe_coil.py)
  add_test(NAME api_offset_face_draft
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_offset_face_draft.py)
  add_test(NAME api_thread
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_thread.py)
  add_test(NAME api_assembly
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_assembly.py)
  add_test(NAME api_rigid_group
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_rigid_group.py)
  add_test(NAME api_emboss
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_emboss.py)
  add_test(NAME api_face_pattern
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_face_pattern.py)
  add_test(NAME api_boundary_fill
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_boundary_fill.py)
  add_test(NAME api_extrude_participants
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_extrude_participants.py)
  add_test(NAME api_move_triad
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_move_triad.py)
  add_test(NAME api_face_appearance
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_face_appearance.py)
  add_test(NAME api_fillet_chord
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_fillet_chord.py)
  add_test(NAME api_split_face_sketch
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_split_face_sketch.py)
  add_test(NAME api_draft_two_sides
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_draft_two_sides.py)
  add_test(NAME api_draft_parting_line
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_draft_parting_line.py)
  add_test(NAME api_replace_face
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_replace_face.py)
  add_test(NAME api_align
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_align.py)
  add_test(NAME api_silhouette_split
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_silhouette_split.py)
  add_test(NAME api_material_library
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_material_library.py)
  add_test(NAME api_plane_along_path
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_plane_along_path.py)
  add_test(NAME api_construct_picks
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_construct_picks.py)
  add_test(NAME api_sketch_more
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_more.py)
  add_test(NAME api_extrude_to_object
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_extrude_to_object.py)
  add_test(NAME api_features
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_features.py)
  add_test(NAME api_sketch_curves
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_curves.py)
  add_test(NAME api_construct_planes
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_construct_planes.py)
  add_test(NAME api_delete_split_face
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_delete_split_face.py)
  add_test(NAME api_sketch_dxf
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_sketch_dxf.py)
  add_test(NAME api_thicken
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_thicken.py)
  add_test(NAME api_rib_web
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_rib_web.py)
  add_test(NAME api_appearance_material
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_appearance_material.py)
  add_test(NAME api_robustness
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_robustness.py)
  add_test(NAME api_incremental_replay
           COMMAND tessera-cli --script ${CMAKE_CURRENT_SOURCE_DIR}/api/test_incremental_replay.py)
endif()

if(TSR_WITH_QT)
  add_test(NAME gui_smoke COMMAND tessera --smoke)
  set_tests_properties(gui_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # Real OpenGL rendering of a model on a virtual X server, when available.
  find_program(XVFB_RUN xvfb-run)
  if(XVFB_RUN)
    add_test(NAME gui_render
             COMMAND ${XVFB_RUN} -a -s "-screen 0 1600x1000x24"
                     $<TARGET_FILE:tessera> --script ${PROJECT_SOURCE_DIR}/examples/demo_model.py
                                            --screenshot ${CMAKE_CURRENT_BINARY_DIR}/gui_render.png)
    set_tests_properties(gui_render PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1")
    # The 3D view starts and draws (here on Mesa's software renderer; run
    # `tessera --gl-check` on a real machine to check its own graphics).
    add_test(NAME gui_gl_check
             COMMAND ${XVFB_RUN} -a -s "-screen 0 1600x1000x24" $<TARGET_FILE:tessera> --gl-check)
    set_tests_properties(gui_gl_check PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb;LIBGL_ALWAYS_SOFTWARE=1"
                         PASS_REGULAR_EXPRESSION "3D view: OK")
  endif()
  # Drawing workspace: views, dimensions, PDF / DXF export (checked by drawing_check.py).
  add_test(NAME gui_drawing
           COMMAND bash -c "$<TARGET_FILE:tessera> --script ${PROJECT_SOURCE_DIR}/examples/demo_model.py --drawing ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing && python3 ${CMAKE_CURRENT_SOURCE_DIR}/drawing_check.py ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing")
  set_tests_properties(gui_drawing PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # Drawing of an assembly: a parts list (item, part, quantity, material) and balloons.
  add_test(NAME gui_drawing_parts
           COMMAND bash -c "$<TARGET_FILE:tessera> --script ${CMAKE_CURRENT_SOURCE_DIR}/gui/assembly_model.py --drawing ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing_parts | grep 'parts=2' | grep -q 'hatchdirs=2' && grep -q Aluminum ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing_parts.dxf && grep -q Block ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing_parts.dxf")
  set_tests_properties(gui_drawing_parts PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # Identical components share a row of the parts list, with their count.
  add_test(NAME gui_drawing_part_copies
           COMMAND bash -c "$<TARGET_FILE:tessera> --script ${CMAKE_CURRENT_SOURCE_DIR}/gui/assembly_copies.py --drawing ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing_part_copies | grep 'parts=2' | grep -q 'qty=1,2 ' && ! grep -q Block2 ${CMAKE_CURRENT_BINARY_DIR}/gui_drawing_part_copies.dxf")
  set_tests_properties(gui_drawing_part_copies PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  if(XVFB_RUN)
    # Live tests: the real app on Xvfb driven by real X11 mouse/keyboard input
    # (scripts/xdrive.py, XTest), with the saved design checked afterwards.
    add_test(NAME live_line_tool
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/line_tool.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/line_tool_check.py)
    add_test(NAME live_extrude_section
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/extrude_arrow.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_sketch.py ${CMAKE_CURRENT_SOURCE_DIR}/live/extrude_arrow_check.py)
    add_test(NAME live_sketch_chamfer_types
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_chamfer_types.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_chamfer_types_check.py)
    add_test(NAME live_sketch_fillet_cross
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_fillet_cross.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_fillet_cross_check.py)
    add_test(NAME live_palette_variants
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/palette_variants.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/palette_variants_check.py)
    add_test(NAME live_sketch_fillet_spline
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_fillet_spline.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_fillet_spline_check.py)
    add_test(NAME live_sketch_offset
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_offset.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_offset_check.py)
    add_test(NAME live_sketch_modify
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_modify.drive ""
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_modify_check.py)
    add_test(NAME live_to_object
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/to_object.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_to_object.py ${CMAKE_CURRENT_SOURCE_DIR}/live/to_object_check.py)
    add_test(NAME live_face_extrude
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/face_extrude.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/face_extrude_check.py)
    add_test(NAME live_marking_menu
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/marking_menu.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/marking_menu_check.py)
    add_test(NAME live_assembly
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/assembly.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_assembly.py ${CMAKE_CURRENT_SOURCE_DIR}/live/assembly_check.py)
    add_test(NAME live_rigid_group
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/rigid_group.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rigid_group.py ${CMAKE_CURRENT_SOURCE_DIR}/live/rigid_group_check.py)
    add_test(NAME live_emboss
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/emboss.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_emboss.py ${CMAKE_CURRENT_SOURCE_DIR}/live/emboss_check.py)
    add_test(NAME live_face_pattern
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/face_pattern.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_pattern.py ${CMAKE_CURRENT_SOURCE_DIR}/live/face_pattern_check.py)
    add_test(NAME live_place_primitive
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/place_primitive.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_place_primitive.py ${CMAKE_CURRENT_SOURCE_DIR}/live/place_primitive_check.py)
    add_test(NAME live_boundary_fill
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/boundary_fill.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_boundary_fill.py ${CMAKE_CURRENT_SOURCE_DIR}/live/boundary_fill_check.py)
    add_test(NAME live_participants
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/participants.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_participants.py ${CMAKE_CURRENT_SOURCE_DIR}/live/participants_check.py)
    add_test(NAME live_to_face
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/to_face.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_to_face.py ${CMAKE_CURRENT_SOURCE_DIR}/live/to_face_check.py)
    add_test(NAME live_move_triad
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/move_triad.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/move_triad_check.py)
    add_test(NAME live_face_appearance
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/face_appearance.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/face_appearance_check.py)
    add_test(NAME live_fillet_chord
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_chord.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_chord_check.py)
    add_test(NAME live_split_sketch
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/split_sketch.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_split_sketch.py ${CMAKE_CURRENT_SOURCE_DIR}/live/split_sketch_check.py)
    add_test(NAME live_draft_sides
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_sides.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_draft_sides.py ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_sides_check.py)
    add_test(NAME live_draft_parting
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_parting.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_draft_parting.py ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_parting_check.py)
    add_test(NAME live_replace_face
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/replace_face.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_replace_face.py ${CMAKE_CURRENT_SOURCE_DIR}/live/replace_face_check.py)
    add_test(NAME live_align
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/align.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_align.py ${CMAKE_CURRENT_SOURCE_DIR}/live/align_check.py)
    add_test(NAME live_silhouette
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/silhouette.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_silhouette.py ${CMAKE_CURRENT_SOURCE_DIR}/live/silhouette_check.py)
    add_test(NAME live_material_library
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/material_library.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/material_library_check.py)
    add_test(NAME live_construct_picks
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/construct_picks.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_construct_picks.py ${CMAKE_CURRENT_SOURCE_DIR}/live/construct_picks_check.py)
    add_test(NAME live_plane_path
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/plane_path.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plane_path.py ${CMAKE_CURRENT_SOURCE_DIR}/live/plane_path_check.py)
    add_test(NAME live_two_sides
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/two_sides.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_sketch.py ${CMAKE_CURRENT_SOURCE_DIR}/live/two_sides_check.py)
    add_test(NAME live_feature_pattern
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/feature_pattern.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py ${CMAKE_CURRENT_SOURCE_DIR}/live/feature_pattern_check.py)
    add_test(NAME live_sketch_habits
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_habits.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_habits_check.py)
    add_test(NAME live_browser_sketch
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_sketch.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_empty.py ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_sketch_check.py)
    add_test(NAME live_value_suggest
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/value_suggest.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_param_rect.py ${CMAKE_CURRENT_SOURCE_DIR}/live/value_suggest_check.py)
    add_test(NAME live_timeline_delete
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_delete.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_delete_check.py)
    add_test(NAME live_project
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/project.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/project_check.py)
    add_test(NAME live_project_link
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/project_link.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/project_link_check.py)
    add_test(NAME live_thread_arrows
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/thread_arrows.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_cylinder.py ${CMAKE_CURRENT_SOURCE_DIR}/live/thread_arrows_check.py)
    add_test(NAME live_fillet_picks
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_picks.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_picks_check.py)
    add_test(NAME live_fillet_value
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_value.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/fillet_value_check.py)
    add_test(NAME live_thin_extrude
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/thin_extrude.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_sketch.py ${CMAKE_CURRENT_SOURCE_DIR}/live/thin_extrude_check.py)
    add_test(NAME live_hole_on_face
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_on_face.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_cylinder.py ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_on_face_check.py)
    add_test(NAME live_browser_rename
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_rename.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_rename_check.py)
    add_test(NAME live_circular_ring
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/circular_ring.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_offset_box.py ${CMAKE_CURRENT_SOURCE_DIR}/live/circular_ring_check.py)
    add_test(NAME live_revolve_ring
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/revolve_ring.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_revolve_rect.py ${CMAKE_CURRENT_SOURCE_DIR}/live/revolve_ring_check.py)
    add_test(NAME live_revolve_axis_line
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/revolve_axis_line.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_revolve_rect.py ${CMAKE_CURRENT_SOURCE_DIR}/live/revolve_axis_line_check.py)
    add_test(NAME live_shell_arrow
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/shell_arrow.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/shell_arrow_check.py)
    add_test(NAME live_break_intersect
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/break_intersect.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_sphere.py ${CMAKE_CURRENT_SOURCE_DIR}/live/break_intersect_check.py)
    add_test(NAME live_sketch_pattern
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_pattern.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_pattern_check.py)
    add_test(NAME live_sketch_pattern_edit
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_pattern_edit.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_pattern_edit_check.py)
    add_test(NAME live_project_point
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/project_point.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/project_point_check.py)
    add_test(NAME live_sketch_text
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_text.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_text_check.py)
    add_test(NAME live_midpoint_line
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/midpoint_line.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/midpoint_line_check.py)
    add_test(NAME live_include_3d
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/include_3d.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/include_3d_check.py)
    add_test(NAME live_spline_handles_trim
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/spline_handles_trim.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/spline_handles_trim_check.py)
    add_test(NAME live_ellipse
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/ellipse.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/ellipse_check.py)
    add_test(NAME live_sketch_tangent_slots
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_tangent_slots.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_tangent_slots_check.py)
    add_test(NAME live_sketch_3pt
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_3pt.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_3pt_check.py)
    add_test(NAME live_driven_dimension
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/driven_dimension.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/driven_dimension_check.py)
    add_test(NAME live_dimension_place
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/dimension_place.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/dimension_place_check.py)
    add_test(NAME live_axis_snap
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/axis_snap.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/axis_snap_check.py)
    add_test(NAME live_sketch_triad
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_triad.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_sketch.py ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_triad_check.py)
    add_test(NAME live_project_edge
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/project_edge.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_chamfer_box.py ${CMAKE_CURRENT_SOURCE_DIR}/live/project_edge_check.py)
    add_test(NAME live_project_surface
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/project_surface.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_sphere.py ${CMAKE_CURRENT_SOURCE_DIR}/live/project_surface_check.py)
    add_test(NAME live_sketch_3d
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_3d.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_3d_check.py)
    add_test(NAME live_curvature
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/curvature.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/curvature_check.py)
    add_test(NAME live_polygons
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/polygons.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/polygons_check.py)
    add_test(NAME live_chamfer_arc
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/chamfer_arc.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/chamfer_arc_check.py)
    add_test(NAME live_spline_snap
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/spline_snap.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/spline_snap_check.py)
    add_test(NAME live_badge_pair
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/badge_pair.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/badge_pair_check.py)
    add_test(NAME live_sketch_curve_set
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_curve_set.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_curve_set_check.py)
    add_test(NAME live_sketch_polish
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_polish.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_polish_check.py)
    add_test(NAME live_hole_snap
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_snap.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate_boss.py ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_snap_check.py)
    add_test(NAME live_orbit_point
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/orbit_point.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py ${CMAKE_CURRENT_SOURCE_DIR}/live/orbit_point_check.py)
    add_test(NAME live_browser_range
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_range.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_three_boxes.py ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_range_check.py)
    add_test(NAME live_joint_face_point
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/joint_face_point.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_assembly.py ${CMAKE_CURRENT_SOURCE_DIR}/live/joint_face_point_check.py)
    add_test(NAME live_hole_edge_ref
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_edge_ref.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_edge_ref_check.py)
    add_test(NAME live_pin_toolbar
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/pin_toolbar.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py)
    add_test(NAME live_browser_axis
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_axis.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/browser_axis_check.py)
    add_test(NAME live_handle_constraint
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/handle_constraint.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/handle_constraint_check.py)
    add_test(NAME live_offset_chain
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/offset_chain.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/offset_chain_check.py)
    add_test(NAME live_extend_spline
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/extend_spline.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/extend_spline_check.py)
    add_test(NAME live_text_path
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/text_path.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/text_path_check.py)
    add_test(NAME live_conic_spline
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/conic_spline.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/conic_spline_check.py)
    add_test(NAME live_tangent_arc
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/tangent_arc.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/tangent_arc_check.py)
    add_test(NAME live_parameters_table
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/parameters_table.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py ${CMAKE_CURRENT_SOURCE_DIR}/live/parameters_table_check.py)
    add_test(NAME live_viewcube
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/viewcube.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py)
    add_test(NAME live_named_views
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/named_views.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py ${CMAKE_CURRENT_SOURCE_DIR}/live/named_views_check.py)
    add_test(NAME live_visual_styles
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/visual_styles.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_stud_block.py)
    add_test(NAME live_tangent_chain
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/tangent_chain.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rounded_box.py ${CMAKE_CURRENT_SOURCE_DIR}/live/tangent_chain_check.py)
    add_test(NAME live_select_other
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/select_other.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/select_other_check.py)
    add_test(NAME live_edge_loop
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/edge_loop.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/edge_loop_check.py)
    add_test(NAME live_preselect
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/preselect.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_two_rects.py ${CMAKE_CURRENT_SOURCE_DIR}/live/preselect_check.py)
    add_test(NAME live_sketch_box
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_box.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/sketch_box_check.py)
    add_test(NAME live_lasso_fillet
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/lasso_fillet.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/lasso_fillet_check.py)
    add_test(NAME live_paint_shell
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/paint_shell.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/paint_shell_check.py)
    add_test(NAME live_canvas_calibrate
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/canvas_calibrate.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_canvas.py ${CMAKE_CURRENT_SOURCE_DIR}/live/canvas_calibrate_check.py)
    add_test(NAME live_select_through
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/select_through.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/select_through_check.py)
    add_test(NAME live_selection_set
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/selection_set.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/selection_set_check.py)
    add_test(NAME live_box_fillet
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/box_fillet.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_face_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/box_fillet_check.py)
    add_test(NAME live_timeline_marker
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_marker.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_rect_extrude.py ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_marker_check.py)
    add_test(NAME live_form_edit
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/form_edit.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/form_edit_check.py)
    add_test(NAME live_readout
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/readout.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py)
    add_test(NAME live_draft_ring
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_ring.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py ${CMAKE_CURRENT_SOURCE_DIR}/live/draft_ring_check.py)
    add_test(NAME live_hole_drag
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_drag.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plate.py ${CMAKE_CURRENT_SOURCE_DIR}/live/hole_drag_check.py)
    add_test(NAME live_context_menu
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/context_menu.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_toolbox.py ${CMAKE_CURRENT_SOURCE_DIR}/live/context_menu_check.py)
    add_test(NAME live_toolbox
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/toolbox.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_toolbox.py ${CMAKE_CURRENT_SOURCE_DIR}/live/toolbox_check.py)
    add_test(NAME live_activate_component
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/activate_component.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_activate_component.py ${CMAKE_CURRENT_SOURCE_DIR}/live/activate_component_check.py)
    add_test(NAME live_component_sketch_flow
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/component_sketch_flow.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/component_sketch_flow_check.py)
    add_test(NAME live_primitive_origin_plane
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/primitive_origin_plane.drive
                          "" ${CMAKE_CURRENT_SOURCE_DIR}/live/primitive_origin_plane_check.py)
    add_test(NAME live_plane_edge
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/plane_edge.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_plane_edge.py ${CMAKE_CURRENT_SOURCE_DIR}/live/plane_edge_check.py)
    add_test(NAME live_timeline_drag
             COMMAND bash ${PROJECT_SOURCE_DIR}/scripts/live-test.sh ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_drag.drive
                          ${CMAKE_CURRENT_SOURCE_DIR}/live/setup_timeline_drag.py ${CMAKE_CURRENT_SOURCE_DIR}/live/timeline_drag_check.py)
    set_tests_properties(live_form_edit live_readout live_draft_ring live_hole_drag live_context_menu live_toolbox live_activate_component live_primitive_origin_plane live_plane_edge live_timeline_drag live_sketch_triad live_project_edge live_place_primitive live_plane_path live_construct_picks live_material_library live_silhouette live_align live_replace_face live_draft_sides live_draft_parting live_split_sketch live_fillet_chord live_face_appearance live_move_triad live_participants live_to_face live_fillet_value live_boundary_fill live_face_pattern live_emboss live_rigid_group live_project_surface live_sketch_3d live_curvature live_polygons live_chamfer_arc live_midpoint_line live_include_3d live_spline_handles_trim live_text_path live_conic_spline live_tangent_arc live_parameters_table live_viewcube live_named_views live_visual_styles live_circular_ring live_revolve_ring live_revolve_axis_line live_shell_arrow live_break_intersect live_sketch_pattern live_sketch_text live_ellipse live_sketch_tangent_slots live_sketch_3pt live_driven_dimension live_dimension_place live_axis_snap live_tangent_chain live_select_other live_edge_loop live_preselect live_sketch_box live_box_fillet live_selection_set live_select_through live_lasso_fillet live_paint_shell live_canvas_calibrate live_timeline_marker live_browser_rename live_hole_on_face live_thin_extrude live_fillet_picks live_thread_arrows live_project live_project_link live_spline_snap live_handle_constraint live_badge_pair live_browser_axis live_sketch_curve_set live_offset_chain live_timeline_delete live_value_suggest live_browser_sketch live_sketch_habits live_feature_pattern live_two_sides live_line_tool live_extrude_section live_sketch_modify live_sketch_offset live_sketch_chamfer_types live_sketch_fillet_spline live_palette_variants live_sketch_fillet_cross live_to_object live_face_extrude live_marking_menu live_assembly live_sketch_polish live_hole_snap live_orbit_point live_pin_toolbar live_hole_edge_ref live_browser_range live_joint_face_point live_sketch_pattern_edit live_project_point live_component_sketch_flow PROPERTIES
                         ENVIRONMENT "TSR_APP=$<TARGET_FILE:tessera>;TSR_CLI=$<TARGET_FILE:tessera-cli>"
                         TIMEOUT 240)
  endif()
endif()

# No test reads or writes the user's own settings (~/.config) or material
# library (~/.local/share): each runs with private ones in the build tree,
# so it starts from the defaults.
# Tests keep their temporary files and screenshots in the build, not /tmp.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-tmp)
get_property(_tsr_tests DIRECTORY PROPERTY TESTS)
foreach(_t IN LISTS _tsr_tests)
  set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
  set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "LIVE_SHOT_DIR=${CMAKE_CURRENT_BINARY_DIR}/live-shots")
  set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config")
  set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "TESSERA_MATERIALS=${CMAKE_CURRENT_BINARY_DIR}/test-materials.json")
endforeach()
