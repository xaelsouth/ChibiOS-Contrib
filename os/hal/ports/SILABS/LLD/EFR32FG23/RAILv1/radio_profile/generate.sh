#!/bin/sh
# Generates autogen/rail_config.[ch] from config/rail/radio_settings.radioconf,
# without the user interface of Simplicity Studio.
#
#   SDK=<simplicity_sdk> PYTHON_DIR=<Studio>/developer/adapter_packs/python ./generate.sh
#
# The configurator needs Python 3.10 with numpy and scipy, both come with Studio.
# Version 2402.6.1 of the configurator was used.
set -e
: "${SDK:=$HOME/Programs/SimplicityStudio/SDKs/simplicity_sdk}"
: "${PYTHON_DIR:=$HOME/Programs/SimplicityStudio_v5/developer/adapter_packs/python}"
CONFIGURATOR=$SDK/platform/radio/efr32_multiphy_configurator
cd "$(dirname "$0")"
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=$CONFIGURATOR:$PYTHON_DIR/ext-site-packages \
  "$PYTHON_DIR/bin/python3" "$CONFIGURATOR/Efr32RadioConfiguratorUcAdapter.py" \
  config/rail/radio_settings.radioconf -o autogen
