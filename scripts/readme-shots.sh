#!/usr/bin/env bash
# Retake the README's screenshots -> docs/readme/<name>.png, each rendered at 1920x1080 and downsampled (Lanczos) to the size it has in the
# README (1280x720; the four Populations shots stay 1920x1080). Same setup as scripts/shots.sh: the SP_* hooks at the top of godot/main.gd,
# xvfb-run and the OpenGL renderer without a display. ONLY="lamprey eye" limits the list. SP_NOBUILD=1 uses the extension as built.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
[ -n "${SP_NOBUILD:-}" ] || scripts/build-gd.sh >/dev/null
cd godot
godot --headless --path . --import >/dev/null 2>&1
out=${OUT:-$root/docs/readme}; mkdir -p "$out"
tmp=$(mktemp -d); trap 'rm -rf "$tmp" override.cfg' EXIT
export SP_RUN=1 SP_NOAUTOSAVE=1 SP_NODISPLAY=1 SP_NOTHROTTLE=1 SP_BUDGET_US=${SP_BUDGET_US:-200000}
im=$(command -v magick || command -v convert)
printf '[display]\nwindow/size/mode=0\nwindow/size/window_width_override=1920\nwindow/size/window_height_override=1080\n' > override.cfg
shot() {   # shot <name> <out size or -> <env assignments...>
  local name=$1 size=$2; shift 2
  case " ${ONLY:-$name} " in *" $name "*) ;; *) return 0 ;; esac
  local png=$tmp/$name.png
  env XDG_DATA_HOME="$tmp/xdg-$name" XDG_CONFIG_HOME="$tmp/cfg-$name" SP_SHOT_AT=3 "$@" SP_SHOT="$png" xvfb-run -a -s "-screen 0 1920x1080x24" godot --path . --rendering-driver opengl3 >/dev/null 2>&1 || true
  [ -f "$png" ] || { echo "MISSING $name"; return 1; }
  if [ "$size" = - ]; then "$im" "$png" -strip "$out/$name.png"; else "$im" "$png" -filter Lanczos -resize "$size!" -strip "$out/$name.png"; fi
  echo "wrote $out/$name.png"
}
P=m_threshold:3:97,m_excitation:3:95,m_convergence:2:88,reflex:2:91
shot lamprey 1280x720 SP_SCREEN=lab SP_TASK=lamprey SP_REF=1 SP_SPEED=1 SP_SIM_UNTIL=6000
shot campaign 1280x720 SP_SCREEN=tasks SP_CHAPTER=invertebrates SP_PROGRESS=$P SP_SHOT_AT=1.5
shot lab-first 1280x720 SP_SCREEN=lab SP_TASK=m_threshold SP_SPEED=1 SP_SHOT_AT=2
shot hint 1280x720 SP_SCREEN=lab SP_TASK=m_inhibition SP_SPEED=1 SP_FAILS=2 SP_HINT=3 SP_VERDICT=1 SP_SHOT_AT=4
shot parts 1280x720 SP_SCREEN=parts SP_PROGRESS=reflex:3:96,worm:2:84,lamprey:1:71 SP_SHOT_AT=1.5
shot heart 1280x720 SP_SCREEN=lab SP_TASK=heart_autonomic SP_REF=1 SP_SPEED=5 SP_SIM_UNTIL=25000
shot limb 1280x720 SP_SCREEN=lab SP_TASK=stretch_reflex SP_REF=1 SP_SPEED=2 SP_SIM_UNTIL=5500
shot lungs 1280x720 SP_SCREEN=lab SP_TASK=breathing SP_REF=1 SP_SPEED=5 SP_SIM_UNTIL=12000
shot eye 1280x720 SP_SCREEN=lab SP_TASK=pupil SP_REF=1 SP_SPEED=5 SP_SIM_UNTIL=20000
shot gut 1280x720 SP_SCREEN=lab SP_TASK=peristalsis SP_REF=1 SP_SPEED=5 SP_SIM_UNTIL=20000
shot boss 1280x720 SP_SCREEN=lab SP_TASK=boss_autonomic_exam SP_REF=1 SP_SPEED=10 SP_SIM_UNTIL=70000 SP_SHOT_AT=4
shot bestiary-leech 1280x720 SP_SCREEN=tasks SP_CHAPTER=leech SP_UNLOCK_ALL=1 SP_SHOT_AT=2
shot bestiary-aplysia 1280x720 SP_SCREEN=tasks SP_CHAPTER=aplysia SP_UNLOCK_ALL=1 SP_SHOT_AT=2
shot dx 1280x720 SP_SCREEN=lab SP_TASK=dx_horner SP_SPEED=5 SP_SIM_UNTIL=8000 "SP_DXPICK=HYP>EW" SP_DXSUBMIT=1 SP_SHOT_AT=4
shot lesion 1280x720 SP_SCREEN=lab SP_TASK=lamprey SP_REF=1 SP_SPEED=1 SP_LESION=sweep SP_LESIONS=pop:E_L
shot populations-map - SP_SCREEN=tasks SP_CHAPTER=populations SP_UNLOCK_ALL=1 SP_PROGRESS=p_accumulate:3:95,p_gamma:2:88,p_coincide:3:92 SP_SHOT_AT=2
shot populations-decide - SP_SCREEN=lab SP_TASK=p_decide SP_REF=1 SP_SPEED=100 SP_SIM_UNTIL=40000 SP_SHOT_AT=4
shot populations-gamma - SP_SCREEN=lab SP_TASK=p_gamma SP_REF=1 SP_SPEED=1 SP_SIM_UNTIL=3000
shot populations-gate - SP_SCREEN=lab SP_TASK=p_gate SP_REF=1 SP_SPEED=100 SP_SIM_UNTIL=15000 SP_SHOT_AT=2
