# Original wall clocks and exported cycles

The material adapter decodes the original data and composes indexed patches over each local base. Slots 11, 12 and 13 are zero-based. Native composition keeps the 16-bit counter and the existing provisional 100 ms wall step. The portable tick selector covers the periodic image indices. The simulation rate, bank selection, patch coordinates, palettes, events, actor actions, direction tables and wrap behavior stay local.

The level provider appends deduplicated full images for editing, preserving the original catalog prefix. A Vortex clip exposes the repeating composed result. A continuous editor clock cannot reproduce a discontinuity at native counter wrap unless the caller supplies the wrapped tick. Native Play retains that counter. Author-defined sequences require Vortex Preview.

Run the animated source test against the local installation. It compares all three publications against the compositor for 384 successive ticks in each zone. The original image count and texel count have their own checks. No decoded assets are required in source control.
