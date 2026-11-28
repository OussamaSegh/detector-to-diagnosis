# Exercise 49.3: notes

- The nearest-neighbor model's error was 0.0019 with a random split of the slices and 0.3177 with
  the split by subject, 170 times more; doing nothing (the noisy images) gives 0.0863
  (`measurements/part12/ch49/results.txt`). With the random split the model looked 45 times
  better than doing nothing; on new subjects it is nearly four times worse. Its "skill" was
  finding the same subject's neighboring slice in the training set.
- Other leaks: the same patient scanned twice, on two dates; the same phantom acquisition
  reconstructed with two settings; a normalization (mean and spread) computed on the whole
  dataset before the split; images chosen for the validation after looking at the results;
  scanner or site, when every image of one site is in one set and the model learns the site.
- The rule: split by the unit that will be new in use (the patient, the scanner, the site),
  before anything is computed from the data, and keep a test set that is looked at once.
