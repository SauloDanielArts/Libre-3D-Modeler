#!/bin/sh
# Libre 3D Modeler: the launcher at the top of the Linux package.
# The program, its data and its icon live in the app/ folder next to this file.
HERE=$(dirname "$(readlink -f "$0")")
exec "$HERE/app/libre3dmodeler" "$@"
