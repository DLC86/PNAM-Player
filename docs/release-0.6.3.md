# PNAM Player 0.6.3 — draft

- Fix loading packed Full+Lite Fasttanh HyperA2 models.
- Add all fixed and six learnable hidden conditioner activation types for HyperA2 and neural FiLMA2, including Full-only and Lite-only models.
- Keep the specialized A2 block path and retain planar SIMD for supported acoustic activations.
- Preserve backward compatibility with existing PNAM models.
