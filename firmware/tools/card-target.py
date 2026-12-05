# Adds the target uploadcard to the firmware's build, so python -m platformio run -t uploadcard
# copies the resources missing or outdated on the memory card in the Teensy, and games/, with
# card-upload.py.
import os

Import("env")

_SCRIPT = os.path.join(env.subst("$PROJECT_DIR"), "firmware", "tools", "card-upload.py")

env.AddCustomTarget(
    name="uploadcard",
    dependencies=None,
    actions=[f'"$PYTHONEXE" "{_SCRIPT}"'],
    title="Upload card",
    description="Copies the missing and outdated resources and games/ onto the memory card over USB",
)
