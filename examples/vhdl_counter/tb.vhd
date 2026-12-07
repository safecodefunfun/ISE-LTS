library ieee;
use ieee.std_logic_1164.all;

entity tb is
end entity;

architecture sim of tb is
  signal clk : std_logic := '0';
  signal led : std_logic;
begin
  clk <= not clk after 10 ns;
  uut: entity work.counter port map(clk => clk, led => led);
  process
  begin
    wait for 2000 ns;
    report "SIM_DONE";
    wait;
  end process;
end architecture;