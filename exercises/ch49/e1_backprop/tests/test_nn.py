# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 49.1: backpropagation through a convolution, checked against
finite differences, and against PyTorch's automatic differentiation when PyTorch is installed."""
import unittest

import numpy as np

from nn import conv2d, conv2d_backward, mse, relu, relu_backward


def numeric_gradient(f, a, eps=1e-6):
    """Central differences of the scalar f() with respect to every element of a (in place)."""
    g = np.zeros_like(a)
    it = np.nditer(a, flags=["multi_index"])
    for _ in it:
        i = it.multi_index
        old = a[i]
        a[i] = old + eps
        up = f()
        a[i] = old - eps
        down = f()
        a[i] = old
        g[i] = (up - down) / (2 * eps)
    return g


class Backprop(unittest.TestCase):
    def setUp(self):
        rng = np.random.default_rng(49)
        self.x = rng.normal(size=(2, 3, 5, 6))
        self.w = rng.normal(size=(4, 3, 3, 3))
        self.b = rng.normal(size=4)
        self.t = rng.normal(size=(2, 4, 5, 6))

    def loss(self):
        return mse(relu(conv2d(self.x, self.w, self.b)), self.t)[0]

    def analytic(self):
        z = conv2d(self.x, self.w, self.b)
        _, dy = mse(relu(z), self.t)
        return conv2d_backward(self.x, self.w, relu_backward(z, dy))

    def test_the_forward_pass_keeps_the_size(self):
        self.assertEqual(conv2d(self.x, self.w, self.b).shape, (2, 4, 5, 6))

    def test_a_single_weight_is_a_shift(self):
        w = np.zeros((1, 1, 3, 3))
        w[0, 0, 0, 1] = 1.0  # the pixel above
        x = np.arange(16.0).reshape(1, 1, 4, 4)
        y = conv2d(x, w, np.zeros(1))
        np.testing.assert_array_equal(y[0, 0, 1:], x[0, 0, :-1])
        np.testing.assert_array_equal(y[0, 0, 0], 0.0)  # the padding

    def test_the_gradient_of_the_weights_and_biases(self):
        _, dw, db = self.analytic()
        np.testing.assert_allclose(dw, numeric_gradient(self.loss, self.w), rtol=1e-5, atol=1e-8)
        np.testing.assert_allclose(db, numeric_gradient(self.loss, self.b), rtol=1e-5, atol=1e-8)

    def test_the_gradient_of_the_input(self):
        dx, _, _ = self.analytic()
        np.testing.assert_allclose(dx, numeric_gradient(self.loss, self.x), rtol=1e-5, atol=1e-8)


class AgainstPyTorch(unittest.TestCase):
    """The optional oracle: skipped where PyTorch is not installed (CR-0040)."""

    def test_the_same_gradients_as_autograd(self):
        try:
            import torch
        except ImportError:
            self.skipTest("PyTorch is not installed: the finite differences are the oracle")
        rng = np.random.default_rng(7)
        x, w, b = rng.normal(size=(2, 3, 8, 8)), rng.normal(size=(5, 3, 3, 3)), rng.normal(size=5)
        tx, tw, tb = (torch.tensor(a, requires_grad=True) for a in (x, w, b))
        y = torch.nn.functional.conv2d(tx, tw, tb, padding=1)
        np.testing.assert_allclose(conv2d(x, w, b), y.detach().numpy(), rtol=1e-10, atol=1e-10)
        (y * y).sum().backward()
        dx, dw, db = conv2d_backward(x, w, 2.0 * conv2d(x, w, b))
        np.testing.assert_allclose(dx, tx.grad.numpy(), rtol=1e-9, atol=1e-9)
        np.testing.assert_allclose(dw, tw.grad.numpy(), rtol=1e-9, atol=1e-9)
        np.testing.assert_allclose(db, tb.grad.numpy(), rtol=1e-9, atol=1e-9)


if __name__ == "__main__":
    unittest.main()
