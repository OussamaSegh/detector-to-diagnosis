# SPDX-License-Identifier: MIT
"""Exercise 49.2, a solution: a residual convolutional denoiser, trained with Adam in numpy.

Three 3 x 3 convolutions (1 -> 8 -> 8 -> 1 channels), ReLU between them; the network predicts the
noise, and the output is the input minus it (a residual network learns a small correction more
easily than a whole image). The loss is the mean squared error against the clean phantom.
"""
import numpy as np

from nn import conv2d, conv2d_backward, mse, relu, relu_backward

SHAPES = [(8, 1, 3, 3), (8, 8, 3, 3), (1, 8, 3, 3)]


def init(seed):
    """He initialization; the last layer small, so that the network starts near the identity."""
    rng = np.random.default_rng(seed)
    params = [[rng.normal(size=s) * np.sqrt(2.0 / (s[1] * 9)), np.zeros(s[0])] for s in SHAPES]
    params[-1][0] *= 0.1
    return params


def forward(params, x):
    """The output, and what the backward pass needs: each layer's input and pre-activation."""
    inputs, pre = [], []
    h = x
    for i, (w, b) in enumerate(params):
        inputs.append(h)
        z = conv2d(h, w, b)
        pre.append(z)
        h = relu(z) if i < len(params) - 1 else z
    return x - h, inputs, pre


def apply(params, x):
    return forward(params, x)[0]


def gradients(params, x, clean):
    out, inputs, pre = forward(params, x)
    loss, d = mse(out, clean)
    g = -d  # out = x - h
    grads = [None] * len(params)
    for i in reversed(range(len(params))):
        if i < len(params) - 1:
            g = relu_backward(pre[i], g)
        g, dw, db = conv2d_backward(inputs[i], params[i][0], g)
        grads[i] = [dw, db]
    return loss, grads


# [snippet:adam]
def train(noisy, clean, epochs=15, batch=16, lr=2e-3, seed=0):
    """Adam (Kingma and Ba, 2015) on mini-batches; returns the parameters and each epoch's mean
    training loss. The same seed gives the same bits."""
    rng = np.random.default_rng(seed)
    params = init(seed)
    m = [[np.zeros_like(a) for a in p] for p in params]
    v = [[np.zeros_like(a) for a in p] for p in params]
    beta1, beta2, eps, step = 0.9, 0.999, 1e-8, 0
    history = []
    for _ in range(epochs):
        order = rng.permutation(len(noisy))
        losses = []
        for start in range(0, len(noisy), batch):
            idx = order[start:start + batch]
            loss, grads = gradients(params, noisy[idx], clean[idx])
            losses.append(loss)
            step += 1
            for p, g, mp, vp in zip(params, grads, m, v):
                for k in range(2):
                    mp[k] = beta1 * mp[k] + (1 - beta1) * g[k]
                    vp[k] = beta2 * vp[k] + (1 - beta2) * g[k] * g[k]
                    m_hat = mp[k] / (1 - beta1 ** step)
                    v_hat = vp[k] / (1 - beta2 ** step)
                    p[k] = p[k] - lr * m_hat / (np.sqrt(v_hat) + eps)
        history.append(float(np.mean(losses)))
    return params, history
# [/snippet:adam]
