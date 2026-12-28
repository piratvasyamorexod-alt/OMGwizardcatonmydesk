# Blender: run with the approved CuteCat-WizardHat-v3.blend.
import bpy, os
s=bpy.context.scene
s.render.fps=30
s.render.resolution_x=s.render.resolution_y=320
s.render.resolution_percentage=100
s.cycles.samples=48;s.cycles.use_denoising=False
s.render.film_transparent=True
s.render.image_settings.file_format='PNG';s.render.image_settings.color_mode='RGBA'
out=os.path.abspath(os.environ.get('WIZARD_RENDER_DIR','wizard-desktop/rendered'));os.makedirs(out,exist_ok=True)
for f in list(range(235,271))+list(range(272,290))+list(range(290,326)):
 s.frame_set(f);s.render.filepath=os.path.join(out,f'frame_{f:04d}.png')
 bpy.ops.render.render(write_still=True)
