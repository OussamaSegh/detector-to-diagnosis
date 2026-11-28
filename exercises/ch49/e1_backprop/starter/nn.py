# SPDX-License-Identifier: MIT
"""Exercise 49.1, the starter: the forward passes are right. conv2d_backward's gradient with
respect to x is a guess: it convolves dy with w as the forward pass does, without asking which
inputs each output read.

TODO: derive dx from the forward pass: output pixel (h, w) read inputs (h + i - 1, w + j - 1) for
i, j in 0..2, so its gradient goes back to exactly those, times the same weights.
"""
import numpy as np


def _patches(x):
    n, c, h, w = x.shape
    p = np.pad(x, ((0, 0), (0, 0), (1, 1), (1, 1)))
    cols = np.empty((n, h, w, c, 3, 3), dtype=x.dtype)
    for i in range(3):
        for j in range(3):
            cols[:, :, :, :, i, j] = p[:, :, i:i + h, j:j + w].transpose(0, 2, 3, 1)
    return cols.reshape(n, h, w, c * 9)


def conv2d(x, w, b):
    k = w.shape[0]
    y = _patches(x) @ w.reshape(k, -1).T + b
    return y.transpose(0, 3, 1, 2)


def conv2d_backward(x, w, dy):
    n, c, h, wd = x.shape
    k = w.shape[0]
    g = dy.transpose(0, 2, 3, 1).reshape(-1, k)
    cols = _patches(x).reshape(-1, c * 9)
    dw = (g.T @ cols).reshape(w.shape)
    db = g.sum(axis=0)
    # "The backward pass of a convolution is a convolution with the same weights."
    wt = w.transpose(1, 0, 2, 3)                          # (C, K, 3, 3)
    dx = conv2d(dy, wt, np.zeros(c))
    return dx, dw, db


def relu(x):
    return np.maximum(x, 0.0)


def relu_backward(x, dy):
    return dy * (x > 0)


def mse(y, t):
    d = y - t
    return float(np.mean(d * d)), 2.0 * d / d.size
