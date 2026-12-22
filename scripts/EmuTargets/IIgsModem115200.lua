--  MAME 0.289's 8530 passes received bits to a receiver clocked from RTxC only
--  while the baud rate generator runs. At 115,200 baud the IIgs's port has RTxC
--  divided by 32 with the generator off, so it receives nothing. MAME fixed it
--  after 0.289 (GitHub #16062). Each write of the modem port's register 14 here
--  also sets bit 0, which turns the generator on. The receiver's clock stays
--  RTxC, so the speed is the one the program sets.

local space, phase, reg = manager.machine.devices[':maincpu'].spaces['program'], 0, 0

local function onwrite (offset, data, mask)
  if phase == 0 then
    reg   = data
    phase = 1
  else
    phase = 0
    if reg == 14 then data = data | 1 end
  end

  return data
end

local function onread (offset, data, mask)
  phase = 0
  return data
end

sccTaps = {
  space:install_write_tap (0x00C038, 0x00C038, 'sccw',  onwrite),
  space:install_read_tap  (0x00C038, 0x00C038, 'sccr',  onread),
  space:install_write_tap (0xE0C038, 0xE0C038, 'sccwe', onwrite),
  space:install_read_tap  (0xE0C038, 0xE0C038, 'sccre', onread),
}
