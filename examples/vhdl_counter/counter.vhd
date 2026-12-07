library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity counter is
  port(clk : in std_logic; led : out std_logic);
end entity;

architecture rtl of counter is
  signal cnt : unsigned(23 downto 0) := (others => '0');
begin
  process(clk)
  begin
    if rising_edge(clk) then
      cnt <= cnt + 1;
      led <= cnt(23);
    end if;
  end process;
end architecture;