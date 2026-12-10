# Star Bunny 32 — compose asset prep (run from anywhere; paths absolute)
# Derives all compose-ready rasters from the committed BG masters + sprite
# sheets. Rules learned the hard way:
#   - model masters are 1200x896 with 2x2 fake pixels: import at HALF res
#     (600x448); non-integer downscale needs -resize (box filter), -sample
#     aliases the fake grid into tile soup
#   - every raster must stay under 1024 unique 8x8 tiles: -blur 0x1 +dither
#     -posterize 2/3 after any compositing
#   - sprite stamps have black plates: composite with -fuzz transparent
#     alpha (NOT -compose Lighten, which erases dark sprites over sky)
#   - pan/zoom maps max 512x384 (64x64 tiles)

$m = "C:\Program Files\ImageMagick-7.1.2-Q16-HDRI\magick.exe"
$ca = "X:\mosaic\games\star-bunny-32\art\compose"
$sp = "X:\mosaic\games\star-bunny-32\art\sprites"
$bg = "X:\mosaic\games\star-bunny-32\art\bgs"
$st = "X:\mosaic\games\star-bunny-32\storyboard"
Set-Location $ca

foreach ($n in "bg_sky_drum","bg_vista","bg_crowd","bg_crowd_bokeh","bg_colonnade","bg_pod_int","bg_calliopea_ext","bg_pod_rear","bg_bay","bg_broken","bg_stars") {
  & $m "$bg\$n.png" -resize 600x448! +dither -posterize 3 "$ca\$n.png" }
foreach ($n in "bg_sky_drum","bg_crowd","bg_crowd_bokeh","bg_pod_int","bg_pod_rear") {
  & $m "$ca\$n.png" -resize 320x240! +dither -posterize 3 "$ca\$n.s.png"; Move-Item -Force "$ca\$n.s.png" "$ca\$n.png" }
foreach ($n in "bg_colonnade","bg_bay") {
  & $m "$ca\$n.png" -resize 512x240! -blur 0x1.2 +dither -posterize 2 "$ca\$n.p.png"; Move-Item -Force "$ca\$n.p.png" "$ca\$n.png" }
& $m "$ca\bg_broken.png" -resize 512x384! -blur 0x1.2 +dither -posterize 2 "$ca\bg_broken.z.png"; Move-Item -Force "$ca\bg_broken.z.png" "$ca\bg_broken.png"

# zoom ladder for the vista shot
& $m "$ca\bg_vista.png" -resize 320x240! +dither -posterize 3 "$ca\zoom_vista_near.png"
& $m "$ca\bg_vista.png" -gravity center -crop 450x338+0+0 +repage -resize 320x240! +dither -posterize 3 "$ca\zoom_vista_mid.png"
& $m "$ca\bg_vista.png" -resize 512x384! +dither -posterize 2 "$ca\zoom_vista_far.png"

# jet stamps (alpha-matted)
foreach ($j in 0..3) {
  & $m "$sp\jet_phase_$j.png" -resize 44x33! -fuzz 8% -transparent black "$ca\jetstamp_$j.png"
  & $m "$sp\jetw_phase_$j.png" -resize 44x33! -fuzz 8% -transparent black "$ca\jetwstamp_$j.png"
}

# flyover panoramas: jets at stepped x positions (3 levels = pseudo-motion)
foreach ($step in 0,1,2) {
  & $m "$ca\bg_vista.png" -gravity north -crop 600x280+0+40 +repage -sample 512x240! "$ca\fly_$step.png"
  foreach ($j in 0..3) { $jx = -30 + $step * 125 + $j * 105; $jy = 16 + ($j % 2) * 28
    & $m "$ca\fly_$step.png" "$ca\jetstamp_$j.png" -geometry "+$jx+$jy" -composite "$ca\fly_$step.png" }
  & $m "$ca\fly_$step.png" -blur 0x1 +dither -posterize 2 "$ca\fly_$step.png"
}
# the strike: crimson jets over the crowd (2 positions)
foreach ($step in 0,1) {
  & $m "$ca\bg_crowd.png" -gravity south -crop 512x240+0+0 "$ca\wrong_$step.png"
  foreach ($j in 0..3) { $jx = 60 + $step * 200 + $j * 110; $jy = 12 + ($j % 2) * 34
    & $m "$ca\wrong_$step.png" "$ca\jetwstamp_$j.png" -geometry "+$jx+$jy" -composite "$ca\wrong_$step.png" }
  & $m "$ca\wrong_$step.png" -blur 0x0.6 +dither -posterize 3 "$ca\wrong_$step.png"
}
# lone fighter: 2 receding positions
$sc = 120; & $m "$ca\bg_broken.png" -gravity center -resize 512x384! +dither -posterize 2 "$ca\lone_0.png"
& $m "$sp\jetw_phase_3.png" -sample "${sc}x${sc}!" "$ca\ltmp.png"
& $m "$ca\lone_0.png" "$ca\ltmp.png" -gravity southeast -geometry "+40+60" -compose Lighten -composite "$ca\lone_0.png"
& $m "$ca\lone_0.png" -blur 0x1 +dither -posterize 2 "$ca\lone_0.png"
$sc2 = 70; & $m "$ca\bg_broken.png" -gravity center -resize 512x384! +dither -posterize 2 "$ca\lone_1.png"
& $m "$sp\jetw_phase_3.png" -sample "${sc2}x${sc2}!" "$ca\ltmp2.png"
& $m "$ca\lone_1.png" "$ca\ltmp2.png" -gravity southeast -geometry "+70+90" -compose Lighten -composite "$ca\lone_1.png"
& $m "$ca\lone_1.png" -blur 0x1 +dither -posterize 2 "$ca\lone_1.png"

# colony shrink levels + title + faces + window
& $m "$ca\bg_calliopea_ext.png" -resize 512x384! "$ca\colony_near.png"
& $m "$ca\bg_calliopea_ext.png" -resize 320x240! "$ca\colony_far.png"
& $m "$st\intro\shot18_title.png" -resize 600x448! -gravity center -sample 512x384! "$ca\title_still.png"
foreach ($n in "emelia_hope","emelia_twinge","emelia_smile","john_alert","john_wide","john_jaw") {
  & $m "$sp\$n.png" -resize 300x300! +dither -posterize 3 "$ca\$n.png" }
& $m "$sp\emelia_window_0.png" -resize 300x300! +dither -posterize 3 "$ca\emelia_window.png"
& $m "$sp\dove_phase_3.png" -sample 200x224! "$ca\dove_plate.png"
& $m "$ca\dove_plate.png" -background black -extent 320x240 "$ca\dove_plate.png"

Write-Host "compose assets ready"
