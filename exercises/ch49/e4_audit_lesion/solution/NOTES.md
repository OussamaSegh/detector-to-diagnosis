# Exercise 49.4: the review

1. **The metric cannot see what matters (blocking).** PSNR is a mean over pixels; a small lesion
   is a few pixels. Smoothing lowers the error of every uniform region and erases the lesion,
   and PSNR counts the first and barely notices the second. Evidence: the agent's choice, sigma
   0.75, keeps 0.676 of the contrast of lesions of radius 1.5 pixels; sigma 0.5 keeps 0.857
   (`measurements/part12/ch49/results.txt`). Fix: a task-based measure, contrast recovery of
   small lesions, as a constraint on the selection, with a threshold that comes from the clinical
   requirement (0.8 here, as an example).
2. **The validation set has no small lesions (blocking).** It was the set at hand, and it holds
   one large hot region per image. A denoiser chosen on it is chosen for images without the
   findings the scan is for. Fix: validate on data that contain what the device must preserve.
3. **The unused argument (major).** `lesions` is accepted "for future use" and ignored: the data
   needed for the right evaluation were passed in, and dropped.
4. **The report (major).** "Improves PSNR by 4.9 dB" is true and is not "improves the images".
   A claim about images in a medical device is a claim about what a reader can see in them.

The corrected selection keeps the candidates that recover 80% of the lesions' contrast and takes
the best PSNR among them: sigma 0.5, which still gains 3.4 dB.
