# SPDX-License-Identifier: MIT
"""The layers of Exercise 49.1 (its solution), given to Exercise 49.2. Arrays are (N, C, H, W).
backward. Arrays are (N, C, H, W): images, channels, rows, columns. Convolutions are 3 x 3 with a
padding of one pixel, so an image keeps its size."""
import numpy as np


def _patches(x):
    """(N, C, H, W) -> (N, H, W, C * 9): each pixel's 3 x 3 neighborhood in every channel."""
    n, c, h, w = x.shape
    p = np.pad(x, ((0, 0), (0, 0), (1, 1), (1, 1)))
    cols = np.empty((n, h, w, c, 3, 3), dtype=x.dtype)
    for i in range(3):
        for j in range(3):
            cols[:, :, :, :, i, j] = p[:, :, i:i + h, j:j + w].transpose(0, 2, 3, 1)
    return cols.reshape(n, h, w, c * 9)


# [snippet:conv]
def conv2d(x, w, b):
    """y[n, k] = b[k] + sum over c and the 3 x 3 window of w[k, c] * x[n, c]."""
    k = w.shape[0]
    y = _patches(x) @ w.reshape(k, -1).T + b          # (N, H, W, K)
    return y.transpose(0, 3, 1, 2)


def conv2d_backward(x, w, dy):
    """The gradients of a loss with respect to x, w and b, given its gradient dy w.r.t. y."""
    n, c, h, wd = x.shape
    k = w.shape[0]
    g = dy.transpose(0, 2, 3, 1).reshape(-1, k)        # (N H W, K)
    cols = _patches(x).reshape(-1, c * 9)              # (N H W, C 9)
    dw = (g.T @ cols).reshape(w.shape)
    db = g.sum(axis=0)
    # dx: each output pixel's gradient flows back to the 9 inputs its window read.
    dcols = (g @ w.reshape(k, -1)).reshape(n, h, wd, c, 3, 3)
    dp = np.zeros((n, c, h + 2, wd + 2), dtype=x.dtype)
    for i in range(3):
        for j in range(3):
            dp[:, :, i:i + h, j:j + wd] += dcols[:, :, :, :, i, j].transpose(0, 3, 1, 2)
    return dp[:, :, 1:-1, 1:-1], dw, db
# [/snippet:conv]


def relu(x):
    return np.maximum(x, 0.0)


def relu_backward(x, dy):
    return dy * (x > 0)


def mse(y, t):
    """The mean squared error and its gradient with respect to y."""
    d = y - t
    return float(np.mean(d * d)), 2.0 * d / d.size
