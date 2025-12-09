class BasicTest;
  rand int x;
  rand int y;
  rand int z;

  constraint c_basic {
    // Comparison constraints
    x > 10;
    x < 100;
    y >= x;
    y <= 50;
    
    // Logical constraints
    (x + y) == z;
  }
endclass : BasicTest

module test_basic_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    BasicTest t = new();

    // Test parameters
    int unsigned N_SAMPLES = 10000;
    int pass_count_custom = 0;
    int pass_count_native = 0;

    initial begin
        $display("========================================================");
        $display("   BASIC CONSTRAINTS TEST");
        $display("========================================================");

        // Test with custom randomizer
        run_test(1'b0, pass_count_custom);
        
        // Test with native randomize
        run_test(1'b1, pass_count_native);
        
        $display("\n=== RESULTS ===");
        $display("Custom randomizer: %0d/%0d samples passed", pass_count_custom, N_SAMPLES);
        $display("Native randomize:  %0d/%0d samples passed", pass_count_native, N_SAMPLES);
        
        if (pass_count_custom == N_SAMPLES && pass_count_native == N_SAMPLES) begin
            $display("TEST PASSED: All constraints satisfied");
        end else begin
            $display("TEST FAILED: Some constraints violated");
        end
        
        randomizerCleanup();
        $finish;
    end

    task automatic run_test(bit use_builtin, ref int pass_count);
        int violations = 0;
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_basic_constraints.t", seed));
            end
            
            // Verify all constraints
            violations = 0;
            
            if (!(t.x > 10)) begin
                $display("ERROR: x > 10 violated (x=%0d)", t.x);
                violations++;
            end
            
            if (!(t.x < 100)) begin
                $display("ERROR: x < 100 violated (x=%0d)", t.x);
                violations++;
            end
            
            if (!(t.y >= t.x)) begin
                $display("ERROR: y >= x violated (y=%0d, x=%0d)", t.y, t.x);
                violations++;
            end
            
            if (!(t.y <= 50)) begin
                $display("ERROR: y <= 50 violated (y=%0d)", t.y);
                violations++;
            end
            
            if (!((t.x + t.y) == t.z)) begin
                $display("ERROR: (x + y) == z violated (x=%0d, y=%0d, z=%0d)", t.x, t.y, t.z);
                violations++;
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("Passed: %0d/%0d samples", pass_count, N_SAMPLES);
    endtask

endmodule